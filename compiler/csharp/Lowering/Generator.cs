// What game C# calls that Purr declares: a command's call (`Rename("Ada")`, `entity.Rename("Ada")`). Written into
// the compilation as C#, per namespace, so the C# compiler checks the calls; the lowering turns them into Purr's own.
// In Unity, a command's call from plain C# submits it. Also which lowering read an assembly's game code, as an assembly
// attribute: a changed lowering changes the assembly, so what is made from the assembly is made again.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Linq;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    [Generator(LanguageNames.CSharp)]
    public sealed partial class Generator : IIncrementalGenerator
    {
        sealed class Compiled : IEquatable<Compiled>
        {
            public static readonly Compiled None = new Compiled(false, ShownFiles.None, "", "", null);

            public readonly bool HasGame;
            public readonly ShownFiles Shown;
            public readonly string Screen;
            public readonly string GodotCommands;
            public readonly string Key; // In Unity's compile, whether or not it has game code: UnityCompile.Key

            Compiled(bool hasGame, ShownFiles shown, string screen, string godotCommands, string key)
            {
                Key = key;
                HasGame = hasGame;
                Shown = shown;
                Screen = screen;
                GodotCommands = godotCommands;
            }

            public Compiled(bool hasGame, ShownFiles shown, string screen, string godotCommands) : this(hasGame, shown, screen, godotCommands, null) { }

            public Compiled Of(string key) => new Compiled(HasGame, Shown, Screen, GodotCommands, key);

            public bool Equals(Compiled other) =>
                other != null && HasGame == other.HasGame && Screen == other.Screen && GodotCommands == other.GodotCommands && Key == other.Key && Shown.Equals(other.Shown);

            public override bool Equals(object other) => Equals(other as Compiled);

            public override int GetHashCode() => unchecked((((HasGame ? 1 : 0) * 397 ^ Shown.GetHashCode()) * 397 ^ Screen.GetHashCode()) * 397 ^ GodotCommands.GetHashCode());
        }

        public void Initialize(IncrementalGeneratorInitializationContext context)
        {
            // The game's files are shown to every generator together, as the first that has a syntax provider asks for them, and
            // the rest of ours runs when each before it has: the lowering begins here (BegunLowering.Early). What is
            // written of it is nothing
            if (UnityCompile.InCompiler)
                context.RegisterSourceOutput(context.SyntaxProvider.CreateSyntaxProvider(static (node, _) => node is CompilationUnitSyntax, static (at, cancel) =>
                {
                    var compilation = at.SemanticModel.Compilation;
                    BegunLowering.Early(compilation, root => GameCode.MayHold(compilation) && Lowerer.DetectHost(compilation) == SimulationHost.Unity ? Begin(compilation, root, cancel) : null, cancel);
                    return false;
                }).Collect(), static (_, _) => { });

            var methods = context.CompilationProvider.Select(static (compilation, cancel) => Commands(compilation, cancel));
            context.RegisterSourceOutput(methods, static (output, commands) =>
            {
                foreach (var file in CommandSources(commands))
                    output.AddSource(file.Key, file.Value);
            });

            // One pass per compilation for the lowering stamp, shown parts (Generator.Shown.cs), and screen sampling (Generator.Screen.cs)
            // (Unity's compile, which alone hands a file that names the project, is asked for the whole lowering at once)
            var compiled = context.CompilationProvider.Combine(context.AdditionalTextsProvider.Where(static file => file.Path.EndsWith(".UnityAdditionalFile.txt", StringComparison.OrdinalIgnoreCase)).Collect())
                .Select(static (compile, cancel) => Analyze(compile.Left, compile.Right, cancel));
            context.RegisterSourceOutput(compiled, static (output, result) =>
            {
                if (result.Key != null)
                    output.AddSource(UnityCompile.KeyFile, UnityCompile.KeySource(result.Key));
                if (!result.HasGame)
                    return;
                output.AddSource("Simulation.Lowering.g.cs", "// Which lowering read this assembly's game code. Don't edit.\n"
                    + "[assembly: global::System.Reflection.AssemblyMetadata(\"" + LoweringKey + "\", \"" + LoweringVersion + "\")]\n");
                foreach (var file in result.Shown.Files)
                    output.AddSource(file.Key, file.Value);
                if (result.Screen.Length > 0)
                    output.AddSource("Simulation.PurrScreen.g.cs", result.Screen);
                if (result.GodotCommands.Length > 0)
                    output.AddSource("Simulation.GodotCommands.g.cs", result.GodotCommands);
            });
        }

        static Compiled Analyze(Compilation compilation, ImmutableArray<AdditionalText> files, CancellationToken cancel)
        {
            if (!GameCode.MayHold(compilation))
                return Compiled.None;
            bool unity = UnityCompile.ProjectFolder(files) != null && Lowerer.DetectHost(compilation) == SimulationHost.Unity;
            string project = unity ? UnityCompile.Root(files, UnityCompile.OutputPath(files, compilation)) : null;
            var begun = BegunLowering.Begin(compilation, unity, project, root => Begin(compilation, root, cancel), cancel);
            if (unity)
                return (begun == null ? Compiled.None : Studied(begun, cancel)).Of(project == null ? null : UnityCompile.Key(compilation, project));
            if (!GameCode.Has(compilation, cancel))
                return Compiled.None;
            if (Lowerer.DetectHost(compilation) == SimulationHost.Godot)
                compilation = GodotNames.Beside(compilation, cancel);
            string godotCommands = GodotCommandInterceptors(compilation, cancel);
            bool needShown = compilation.SyntaxTrees.Any(tree => MayHaveParts(tree, cancel));
            bool needScreen = compilation.SyntaxTrees.Any(tree => MayHaveScreen(tree, cancel));
            if (!needShown && !needScreen)
                return new Compiled(true, ShownFiles.None, "", godotCommands);
            try
            {
                return Of(compilation, Lowerer.GeneratorStudy(compilation, needShown, needScreen, cancel), godotCommands);
            }
            catch (OperationCanceledException)
            {
                throw;
            }
            catch (Exception)
            {
                // The lowering runs the same study, and says what went wrong where it can be read (PCS0999)
                return new Compiled(true, ShownFiles.None, "", godotCommands);
            }
        }

        static Compiled Of(Compilation compilation, (IReadOnlyList<ShownPart> Shown, ScreenStudy Screen) study, string godotCommands) =>
            new Compiled(true, study.Shown.Count == 0 ? ShownFiles.None : new ShownFiles(ShownSources(study.Shown)),
                !study.Screen.Any ? "" : ScreenSource(compilation.AssemblyName ?? "Game", study.Screen), godotCommands);

        // In Unity's compile: begins the lowering the analyzer takes the end of. Null where nothing is simulated
        static BegunLowering Begin(Compilation compilation, string root, CancellationToken cancel)
        {
            var simulated = GameCode.SimulatedTrees(compilation, cancel);
            if (simulated == null)
                return null;
            var commands = Commands(compilation, cancel); // (which reads every file's words at once)
            bool needShown = compilation.SyntaxTrees.Any(tree => MayHaveParts(tree, cancel));
            bool needScreen = compilation.SyntaxTrees.Any(tree => MayHaveScreen(tree, cancel));
            var calls = CommandSources(commands).Select(file => CSharpSyntaxTree.ParseText(SourceText.From(file.Value, Encoding.UTF8),
                (CSharpParseOptions)compilation.SyntaxTrees.First().Options, WritesTo + file.Key, cancel)).ToList();
            return new BegunLowering(calls.Count == 0 ? compilation : compilation.AddSyntaxTrees(calls), compilation.SyntaxTrees, simulated, root,
                needShown || needScreen ? lowerer => Of(compilation, lowerer.Studied(needShown, needScreen), "") : (Func<Lowerer, object>)null, cancel);
        }

        // ...and what its study has for the files written here
        static Compiled Studied(BegunLowering begun, CancellationToken cancel)
        {
            if (!begun.Studies)
                return new Compiled(true, ShownFiles.None, "", "");
            try
            {
                return (Compiled)begun.Studied(cancel);
            }
            catch (OperationCanceledException)
            {
                throw;
            }
            catch (Exception)
            {
                // The analyzer, which takes the end of it, says what went wrong (PCS0999)
                return new Compiled(true, ShownFiles.None, "", "");
            }
        }

        // The folder the compiler gives this generator's files, and whether a file is one of them
        static readonly string WritesTo = typeof(Generator).Assembly.GetName().Name + "/" + typeof(Generator).FullName + "/";

        internal static bool Wrote(SyntaxTree tree) => tree.FilePath != null && tree.FilePath.Replace('\\', '/').Contains("/" + typeof(Generator).FullName + "/");

        // The assembly attribute's key, and the lowering's version: its own module's id, which a build of changed
        // sources changes
        public const string LoweringKey = "Simulation.Lowering";
        public static readonly string LoweringVersion = typeof(Generator).Assembly.ManifestModule.ModuleVersionId.ToString("N");

        // The static methods marked [Command], in the files' order. Looked for where the mark's word is: the compiler's
        // own searches walk every node of every file
        static ImmutableArray<IMethodSymbol> Commands(Compilation compilation, CancellationToken cancel)
        {
            Lowerer.ReadWords(compilation.SyntaxTrees, cancel);
            // (`global using Order = PurrNet.Cheetah.CommandAttribute;` in one file is a mark in any)
            bool anywhere = compilation.SyntaxTrees.Any(tree => Lowerer.MayHaveAny(tree, CommandWords.Skip(1)) && Lowerer.MayHaveAny(tree, new[] { "global" }));
            return compilation.SyntaxTrees.Where(tree => anywhere || Lowerer.MayHaveAny(tree, CommandWords))
                .Select(tree => compilation.GetSemanticModel(tree))
                .SelectMany(model => model.SyntaxTree.Declared<MethodDeclarationSyntax>().Where(m => m.AttributeLists.Count > 0 && m.Modifiers.Any(SyntaxKind.StaticKeyword))
                    .Select(m => model.GetDeclaredSymbol(m, cancel) as IMethodSymbol))
                .Where(m => m != null && m.IsStatic && IsCommand(m)).ToImmutableArray();
        }

        static readonly string[] CommandWords = { "Command", "CommandAttribute" };

        internal static bool IsCommand(IMethodSymbol m) =>
            !m.GetAttributes().Any(a => a.AttributeClass?.Name == "LocalAttribute" && Lowerer.NamespaceEquals(a.AttributeClass.ContainingNamespace, "PurrNet.Cheetah")) &&
            m.GetAttributes().Any(a => a.AttributeClass?.Name == "CommandAttribute" && Lowerer.NamespaceEquals(a.AttributeClass.ContainingNamespace, "PurrNet.Cheetah"));

        const string DevMark = "[global::PurrNet.Cheetah.Dev]"; // (Lowerer.Dev.cs)

        static List<KeyValuePair<string, string>> CommandSources(IEnumerable<IMethodSymbol> commands)
        {
            var files = new List<KeyValuePair<string, string>>();
            foreach (var group in commands.GroupBy(m => m.ContainingNamespace.IsGlobalNamespace ? "" : m.ContainingNamespace.ToDisplayString()))
            {
                var text = new StringBuilder();
                text.Append("// Generated by PurrNet.Cheetah from your [Command] methods. Don't edit.\n");
                text.Append("#pragma warning disable\n");
                if (group.Key.Length > 0)
                    text.Append("namespace ").Append(group.Key).Append("\n{\n");

                text.Append("public static partial class PurrCommands\n{\n");
                var taken = new HashSet<string>(StringComparer.Ordinal);
                foreach (var command in group)
                {
                    // Two classes' commands that take the same values would be one method twice: the lowering says so
                    // at the second (PCS0019)
                    if (Faces(command).Any(taken.Contains))
                        continue;
                    taken.UnionWith(Faces(command));
                    // Purr's name for it, as the lowering writes it: its namespace's, its class's and its own
                    string purrName = Lowerer.QualifiedMethod(command);
                    var payload = command.Parameters.Where(IsPayload).ToList();
                    string parameters = string.Join(", ", payload.Select(p => p.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + " " + Escape(p.Name) + Default(p)));
                    string values = payload.Count == 0 ? "new object[0]" : "new object[] { " + string.Join(", ", payload.Select(p => Escape(p.Name))) + " }";
                    text.Append("    /// <summary>Sends the command `").Append(command.Name).Append("`. From simulated code, it runs at the end of the tick.</summary>\n");
                    // A [Dev] command's calls are [Dev] with it, so code a release has can't make them either
                    string dev = Lowerer.IsDev(command) ? "    " + DevMark + "\n" : "";
                    text.Append(dev).Append("    public static void ").Append(command.Name).Append('(').Append(parameters).Append(") => global::PurrNet.Cheetah.Commands.Submit(\"")
                        .Append(purrName).Append("\", null, ").Append(values).Append(");\n");
                    text.Append(dev).Append("    public static void ").Append(command.Name).Append("(this global::PurrNet.Cheetah.Entity entity").Append(parameters.Length > 0 ? ", " + parameters : "")
                        .Append(") => global::PurrNet.Cheetah.Commands.Submit(\"").Append(purrName).Append("\", entity, ").Append(values).Append(");\n");
                }
                text.Append("}\n");

                if (group.Key.Length > 0)
                    text.Append("}\n");
                files.Add(new KeyValuePair<string, string>("PurrNet.Cheetah." + (group.Key.Length == 0 ? "Global" : group.Key) + ".g.cs", text.ToString()));
            }
            return files;
        }

        // The two methods PurrCommands has for a command, the match's and an entity's, as C# tells overloads apart
        internal static string[] Faces(IMethodSymbol command)
        {
            string passed = string.Join(", ", command.Parameters.Where(IsPayload).Select(p => p.Type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat)));
            return new[] { command.Name + "(" + passed + ")", command.Name + "(global::PurrNet.Cheetah.Entity" + (passed.Length > 0 ? ", " + passed : "") + ")" };
        }

        // What a call passes: everything but what the match hands the command's code (the lowering's own rule,
        // Lowerer.IsPayload). The first Entity is the entity the command is for; one after it is a value the caller
        // sends.
        internal static bool IsPayload(IParameterSymbol p)
        {
            if (p.GetAttributes().Any(a => a.AttributeClass?.Name == "SenderAttribute"))
                return false;
            var type = p.Type as INamedTypeSymbol;
            if (type == null)
                return true;
            if (IsEntity(type))
                return !SymbolEqualityComparer.Default.Equals((p.ContainingSymbol as IMethodSymbol)?.Parameters.FirstOrDefault(first => first.Type is INamedTypeSymbol t && IsEntity(t)), p);
            if ((type.Name == "World" || type.Name == "Query") && Lowerer.NamespaceEquals(type.ContainingNamespace, "PurrNet.Cheetah"))
                return false;
            if (type.AllInterfaces.Any(i => (i.Name == "IComponent" || i.Name == "ISingleton" || i.Name == "IInput" || i.Name == "IScene") && Lowerer.NamespaceEquals(i.ContainingNamespace, "PurrNet.Cheetah")))
                return false;
            // Purr's own singletons and devices (Time, Session, Devices) aren't sent either; where a hand or a headset is
            // is a value like any other.
            if (Lowerer.IsApiSpace(type.ContainingNamespace) && type.DeclaringSyntaxReferences.Length == 0 && type.IsValueType && type.Name != "TrackedTransform")
                return false;
            return true;
        }

        static bool IsEntity(INamedTypeSymbol type) => type.Name == "Entity" && Lowerer.NamespaceEquals(type.ContainingNamespace, "PurrNet.Cheetah");

        static string Default(IParameterSymbol p)
        {
            if (!p.HasExplicitDefaultValue)
                return "";
            var syntax = p.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() as ParameterSyntax;
            return syntax?.Default != null ? " " + syntax.Default : "";
        }

        static string Escape(string name) => SyntaxFacts.GetKeywordKind(name) != SyntaxKind.None ? "@" + name : name;
    }
}
