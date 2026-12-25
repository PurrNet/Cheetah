// purr-cs --fixes <folder>: each `<name>.cs` there, with every quick fix applied one at a time (the first one offered
// for each diagnostic, until none is left), must read exactly as its `<name>.fixed.cs`. With --update, that file is
// written instead: read what changed in it before keeping it.
//
// The fixes are the provider dev.purrnet.cheetah ships to the IDEs (Runtime/Api/Analyzer/IDE~, which
// compiler/csharp/Analyzer/build.mjs builds), loaded as an IDE loads it: from its file, with the host's Roslyn. And as
// an IDE has it from a project Unity wrote (Editor/PurrIdeFixes.cs), the shipped analyzer and that DLL are handed to a
// compilation as its analyzers first: the analyzer reports, the fixes' DLL holds no analyzer and fails no load, and the
// provider offers a fix at what the analyzer said. A folder outside a checkout of the package uses the project's own
// provider. A script that names PCS0938 is asked of purrc first, as the last build an IDE has the list of (compiler/
// csharp/Lowering/UntestedUses.cs): each fix is then of the script as it is, by that build's list.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.Loader;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CodeActions;
using Microsoft.CodeAnalysis.CodeFixes;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp;
using PurrNet.Cheetah.CSharp.CodeFixes;

static class FixesTest
{
    const string Analyzer = "PurrNet.Cheetah.CSharp.Analyzer.dll";
    const string Fixes = "PurrNet.Cheetah.CSharp.CodeFixes.dll";

    // The package's analyzer folder above a test folder (unity/dev.purrnet.cheetah/Runtime/Api/Analyzer), or null
    static string ShippedFolder(string folder)
    {
        for (var dir = new DirectoryInfo(Path.GetFullPath(folder)); dir != null; dir = dir.Parent)
        {
            var analyzers = Path.Combine(dir.FullName, "unity", "dev.purrnet.cheetah", "Runtime", "Api", "Analyzer");
            if (Directory.Exists(analyzers))
                return analyzers;
        }
        return null;
    }

    // An IDE's way with an analyzer's DLL: a load context of its own, Roslyn's and .NET's assemblies the host's
    sealed class IdeContext : AssemblyLoadContext
    {
        readonly string folder;

        public IdeContext(string folder) : base("PurrNet IDE " + folder) => this.folder = folder;

        protected override Assembly Load(AssemblyName name)
        {
            if (Default.Assemblies.Any(a => a.GetName().Name == name.Name))
                return null;
            var path = Path.Combine(folder, name.Name + ".dll");
            return File.Exists(path) ? LoadFromAssemblyPath(path) : null;
        }
    }

    sealed class IdeLoader : IAnalyzerAssemblyLoader
    {
        readonly ConcurrentDictionary<string, IdeContext> contexts = new ConcurrentDictionary<string, IdeContext>(StringComparer.OrdinalIgnoreCase);

        public void AddDependencyLocation(string fullPath) { }

        // Each DLL once: the provider is loaded by itself, and again as an analyzer reference
        public Assembly LoadFromPath(string fullPath)
        {
            var context = contexts.GetOrAdd(Path.GetDirectoryName(fullPath), f => new IdeContext(f));
            var name = AssemblyName.GetAssemblyName(fullPath).Name;
            lock (context)
                return context.Assemblies.FirstOrDefault(a => a.GetName().Name == name) ?? context.LoadFromAssemblyPath(fullPath);
        }
    }

    static readonly IdeLoader loader = new IdeLoader();

    // The provider in the package's fixes DLL, or null with why
    static CodeFixProvider Shipped(string analyzers, out string why)
    {
        var path = Path.Combine(analyzers, "IDE~", Fixes);
        why = null;
        if (!File.Exists(path))
        {
            why = $"the package has no {path}: run `node compiler/csharp/Analyzer/build.mjs`";
            return null;
        }
        var assembly = loader.LoadFromPath(path);
        var types = assembly.GetTypes().Where(t => typeof(CodeFixProvider).IsAssignableFrom(t) && t.GetCustomAttributes<ExportCodeFixProviderAttribute>().Any()).ToList();
        if (types.Count != 1)
        {
            why = $"{path} has {types.Count} exported code fix providers, not one";
            return null;
        }
        return (CodeFixProvider)Activator.CreateInstance(types[0]);
    }

    // The analyzer and the fixes as an IDE has them from a project's two <Analyzer> items: what failed, or null
    static string Beside(string analyzers, string folder, CodeFixProvider fixer, List<MetadataReference> references)
    {
        var failures = new List<string>();
        var analyzer = new AnalyzerFileReference(Path.Combine(analyzers, Analyzer), loader);
        var fixes = new AnalyzerFileReference(Path.Combine(analyzers, "IDE~", Fixes), loader);
        foreach (var reference in new[] { analyzer, fixes })
            reference.AnalyzerLoadFailed += (_, e) => failures.Add($"{Path.GetFileName(reference.FullPath)} failed to load: {e.Message}");
        var found = analyzer.GetAnalyzers(LanguageNames.CSharp);
        if (found.Length == 0)
            return $"{Analyzer} has no analyzer for C#" + string.Concat(failures.Select(f => "; " + f));
        if (fixes.GetAnalyzersForAllLanguages().Length != 0 || fixes.GetGeneratorsForAllLanguages().Length != 0)
            return $"{Fixes} holds an analyzer or a generator, which every compile would run";
        if (failures.Count > 0)
            return string.Join("; ", failures);
        // Each script that C# compiles: the analyzer says its errors (C#'s own come first, there as in Unity), and the
        // provider offers fixes at them (not at each: an id's fix isn't offered where it can't keep what the script
        // means, an enum stored as a long with a member an int doesn't hold)
        int heard = 0, offered = 0;
        foreach (var source in Directory.GetFiles(folder, "*.cs").Where(p => !p.EndsWith(".fixed.cs", StringComparison.Ordinal)).OrderBy(p => p, StringComparer.Ordinal))
        {
            var tree = CSharpSyntaxTree.ParseText(File.ReadAllText(source), new CSharpParseOptions(LanguageVersion.Preview), source);
            var compilation = CSharpCompilation.Create("Game", new[] { tree }, references, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
            if (compilation.GetDiagnostics().Any(d => d.Severity == DiagnosticSeverity.Error))
                continue;
            var all = compilation.WithAnalyzers(found).GetAnalyzerDiagnosticsAsync().Result;
            var broken = all.FirstOrDefault(d => d.Id.StartsWith("AD", StringComparison.Ordinal));
            if (broken != null)
                return $"the shipped analyzer failed on {Path.GetFileName(source)}: {broken}";
            var said = all.Where(d => d.Id.StartsWith("PCS", StringComparison.Ordinal) && d.Severity == DiagnosticSeverity.Error).ToList();
            heard += said.Count;
            var workspace = new AdhocWorkspace();
            var project = workspace.AddProject(ProjectInfo.Create(ProjectId.CreateNewId(), VersionStamp.Default, "Game", "Game", LanguageNames.CSharp,
                compilationOptions: compilation.Options, parseOptions: tree.Options, metadataReferences: references));
            var document = workspace.AddDocument(project.Id, Path.GetFileName(source), tree.GetText());
            foreach (var diagnostic in said.Where(d => fixer.FixableDiagnosticIds.Contains(d.Id)))
            {
                var actions = new List<CodeAction>();
                fixer.RegisterCodeFixesAsync(new CodeFixContext(document, diagnostic, (action, _) => actions.Add(action), CancellationToken.None)).Wait();
                offered += actions.Count > 0 ? 1 : 0;
            }
        }
        if (heard == 0)
            return "the shipped analyzer said no error of any script here that C# compiles";
        return offered == 0 ? "the shipped provider was offered none of the shipped analyzer's errors" : null;
    }

    public static int Run(string folder, IEnumerable<MetadataReference> references, Func<LoweringResult, UntestedUses> asked, bool update = false)
    {
        var analyzers = ShippedFolder(folder);
        CodeFixProvider fixer = new PurrFixes();
        if (analyzers != null)
        {
            fixer = Shipped(analyzers, out var why);
            var beside = fixer == null ? why : Beside(analyzers, folder, fixer, references.ToList());
            Console.WriteLine((beside == null ? "ok     " : "FAILED ") + "the package's analyzer and IDE fixes" + (beside == null ? "" : ": " + beside));
            if (beside != null)
            {
                // ...said where `--tests` shows it too, which quiets the fixes' own lines
                Console.Error.WriteLine("fixes: " + beside);
                return 1;
            }
        }
        int failed = 0, run = 0;
        foreach (var path in Directory.GetFiles(folder, "*.cs").Where(p => !p.EndsWith(".fixed.cs", StringComparison.Ordinal)).OrderBy(p => p, StringComparer.Ordinal))
        {
            run++;
            var fixedPath = Path.ChangeExtension(path, ".fixed.cs");
            var expected = File.Exists(fixedPath) ? File.ReadAllText(fixedPath).Replace("\r\n", "\n") : "";
            var text = File.ReadAllText(path).Replace("\r\n", "\n");
            var refs = references.ToList();
            UntestedUses untested = null;
            for (int round = 0; round < 32; round++)
            {
                var workspace = new AdhocWorkspace();
                var project = workspace.AddProject(ProjectInfo.Create(ProjectId.CreateNewId(), VersionStamp.Default, "Game", "Game", LanguageNames.CSharp,
                    compilationOptions: new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary),
                    parseOptions: new CSharpParseOptions(LanguageVersion.Preview), metadataReferences: refs));
                var document = workspace.AddDocument(DocumentInfo.Create(DocumentId.CreateNewId(project.Id), Path.GetFileName(path),
                    loader: TextLoader.From(TextAndVersion.Create(SourceText.From(text), VersionStamp.Default)), filePath: Path.GetFullPath(path).Replace('\\', '/')));
                var compilation = document.Project.GetCompilationAsync().Result;
                var diagnostics = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
                if (diagnostics.Count == 0)
                {
                    var lowered = Lowerer.Lower(compilation);
                    if (untested == null && text.Contains(UntestedUses.Id) && !lowered.Failed)
                        untested = asked(lowered);
                    diagnostics = lowered.Diagnostics.Concat(untested?.In(compilation.SyntaxTrees) ?? Enumerable.Empty<LoweringDiagnostic>())
                        .Select(d => Diagnostic.Create(new DiagnosticDescriptor(d.Id, d.Id, "{0}", "PurrNet Cheetah",
                            d.IsHint ? DiagnosticSeverity.Info : DiagnosticSeverity.Error, true,
                            description: d.Message == d.Summary ? null : d.Message), d.Location, d.Summary)).ToList();
                }
                // The first diagnostic a fix is offered for and changes the text for: one whose id has a fix that is
                // not offered here (an enum stored as a long with a member an int doesn't hold) is left as written
                string changed = null;
                foreach (var fixable in diagnostics.Where(d => fixer.FixableDiagnosticIds.Contains(d.Id)))
                {
                    var actions = new List<CodeAction>();
                    var context = new CodeFixContext(document, fixable, (action, _) => actions.Add(action), CancellationToken.None);
                    fixer.RegisterCodeFixesAsync(context).Wait();
                    if (actions.Count == 0)
                        continue;
                    var operation = actions[0].GetOperationsAsync(CancellationToken.None).Result.OfType<ApplyChangesOperation>().First();
                    var after = operation.ChangedSolution.GetDocument(document.Id).GetTextAsync().Result.ToString();
                    if (after == text)
                        continue;
                    changed = after;
                    break;
                }
                if (changed == null)
                    break;
                text = changed;
            }
            text = text.Replace("\r\n", "\n");
            if (update && text != expected)
            {
                File.WriteAllText(fixedPath, text);
                expected = text;
            }
            bool ok = text == expected;
            Console.WriteLine((ok ? "ok     " : "FAILED ") + Path.GetFileName(path));
            if (!ok)
            {
                failed++;
                var a = expected.Split('\n');
                var b = text.Split('\n');
                for (int line = 0; line < Math.Max(a.Length, b.Length); line++)
                {
                    var was = line < a.Length ? a[line] : "<end>";
                    var now = line < b.Length ? b[line] : "<end>";
                    if (was == now)
                        continue;
                    Console.WriteLine($"  line {line + 1}: expected `{was}`");
                    Console.WriteLine($"  line {line + 1}: fixed to `{now}`");
                    break;
                }
            }
        }
        return failed == 0 ? 0 : 1;
    }
}
