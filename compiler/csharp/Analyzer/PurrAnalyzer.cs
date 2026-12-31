// The lowering inside a C# compile: Unity's (dev.purrnet.cheetah ships this DLL labelled RoslynAnalyzer beside PurrNet.Cheetah.Api's
// asmdef, so it runs for the assemblies that reference PurrNet.Cheetah.Api, directly or through others) and an IDE's (the same
// DLL, which Unity's generated projects list). Each of the lowering's diagnostics is an error at its C# place, with its PCS id, so Purr's rules
// stop a compile as C#'s own do; its hints (PCS0900 on: code that lowers, and what it costs) are messages, which an IDE
// shows with their fixes and which stop nothing (two are warnings, which Unity's Console shows too:
// LoweringDiagnostic.IsWarning). Inside Unity's compile alone it also writes the assembly's Purr to
// <project>/Library/Purr/csharp/<assembly>.purr, which `purr unity` builds with the project's .purr files, and beside
// it <assembly>.identities.json, what Unity's side needs of each simulated identity: Unity's compile passes its own
// additional file, <assembly>.UnityAdditionalFile.txt, holding the project's folder; an IDE's analysis passes none
// and writes nothing. A compile run beside Unity's own (Editor/PurrSideCompile.cs) names another folder in that file.
// Unity's also keeps what it wrote on the machine, by the key its assembly names, and while a match plays only there
// (Editor/CodeGen/KeptLowerings.cs, Editor/PurrLiveHold.cs).
//
// A hint only the whole game decides (PCS0900: whether an entity can be under a parent) is said where the analysis
// is handed the schedule of the game's last build, and that schedule keeps the hint's method on one thread for the
// hint's reason. dev.purrnet.cheetah hands it to an IDE: it adds the file Library/Purr/ide/<ScheduleFile> to the
// projects Unity writes for IDEs, as an additional file, and writes the last build's schedule into it (Editor/
// PurrIde.cs). The hint's place is this analysis's own, of the code as it is now; only whether the schedule holds it
// is the last build's, so it follows a change elsewhere in the game one build late, and a project that was never
// built is told none. Unity's own compile is handed no such file, and Unity's Console shows no message of this
// severity: there the editor says them (Editor/PurrHints.cs).

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Runtime.CompilerServices;
using System.Text;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.Kept;

namespace PurrNet.Cheetah.CSharp
{
    [DiagnosticAnalyzer(LanguageNames.CSharp)]
    public sealed class PurrAnalyzer : DiagnosticAnalyzer
    {
        // The lowering's ids, PCS0000 to PCS0999: Roslyn takes only diagnostics an analyzer said it reports, and the
        // lowering's list grows, so every id of the range is one, its message the lowering's own.
        const int Ids = 1000;
        const int GodotIds = 100;
        // No help link yet: the pages for each id, which the design asks for, aren't written
        const string Category = "PurrNet Cheetah";

        // An exception in the lowering itself: said, rather than the compile going on as if the code were fine
        internal const string Failed = "PCS0999";

        static readonly DiagnosticDescriptor[] byNumber = Enumerable.Range(0, Ids).Select(Describe).ToArray();
        static readonly DiagnosticDescriptor[] godotByNumber = Enumerable.Range(0, GodotIds).Select(DescribeGodot).ToArray();
        static readonly ImmutableArray<DiagnosticDescriptor> supported = ImmutableArray.Create(byNumber.Concat(godotByNumber).ToArray());

        static DiagnosticDescriptor DescribeGodot(int number) =>
            new DiagnosticDescriptor("PGC" + number.ToString("D4"), "This Godot C# can't be compiled for the simulation", "{0}", Category, DiagnosticSeverity.Error, isEnabledByDefault: true);

        // The name of the additional file that holds the schedule of the game's last build (Editor/PurrIde.cs writes
        // it and names it to the IDEs' projects)
        public const string ScheduleFile = "PurrNet.Cheetah.schedule.txt";

        // What a hint held to that schedule ends with, where a developer reads the hint
        internal const string AsOfLastBuild = " (From the last build in the Unity editor.)", AsOfLastBuildInGodot = " (From the last build in the Godot editor.)";

        const string HintsDescription =
            "A hint doesn't stop the build. Some hints depend on the whole game, so they come from the last build in the Unity editor. " +
            "Unity's Console and Tools > PurrNet Cheetah > Schedule show the same hints after each build.";

        static DiagnosticDescriptor Describe(int number)
        {
            var id = "PCS" + number.ToString("D4");
            // Code that lowers and won't do what it reads as: a warning, which Unity's Console shows
            if (LoweringDiagnostic.IsWarningId(id))
                return new DiagnosticDescriptor(id, number == 601 ? "Plain C# can't see this value of the match" : number == 946 ? "The match's text isn't C#'s" : "This changes this machine only", "{0}", Category, DiagnosticSeverity.Warning, isEnabledByDefault: true);
            // A hint is said of code that lowers: no error, and no warning for Unity's Console to fill with
            // (PCS0920 to PCS0929 say what a shown line is and when it runs, which for one kept true costs the simulation nothing)
            if (LoweringDiagnostic.IsHintId(id))
                return new DiagnosticDescriptor(id, number >= 920 && number < 930 ? "This line runs outside the simulation" : "Hint for simulated code", "{0}", Category,
                    DiagnosticSeverity.Info, isEnabledByDefault: true, description: number >= 920 && number < 930 ? null : HintsDescription);
            return new DiagnosticDescriptor(id, "This C# can't be compiled for the simulation", "{0}", Category, DiagnosticSeverity.Error,
                isEnabledByDefault: true);
        }

        public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics => supported;

        public override void Initialize(AnalysisContext context)
        {
            context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
            context.EnableConcurrentExecution();
            context.RegisterCompilationAction(Analyze);
        }

        // dev.purrnet.cheetah's assemblies and dev.purrnet.cheetah.generated's, which hold no game code
        internal static readonly string[] PackageAssemblies = GameCode.PackageAssemblies;

        // An IDE (Rider, Visual Studio) references another project of the solution, PurrNet.Cheetah.Api's or a
        // game assembly's, by its compilation, so its symbols carry source; Unity's compile references them by their
        // DLLs. The lowering takes source for the game's own code (a helper it lowers, a tree it asks a model of), so
        // each such project is handed to it as metadata, as Unity's compile has it. The metadata of a project is made
        // once for each compilation of it the IDE holds, which it keeps until that project is edited.
#pragma warning disable RS1008 // its keys are weak: it keeps no compilation alive
        static readonly ConditionalWeakTable<Compilation, Skeleton> skeletons = new ConditionalWeakTable<Compilation, Skeleton>();
#pragma warning restore RS1008

        sealed class Skeleton
        {
            public ImmutableArray<byte> Image; // default where its declarations don't compile
        }

        internal static Compilation AsUnityCompiles(Compilation compilation, CancellationToken cancel)
        {
            var projects = compilation.References.OfType<CompilationReference>().ToList();
            if (projects.Count == 0) return compilation;
            // A copy: the compiler's own is never changed (Analyze, at its Clone)
            compilation = compilation.Clone();
            foreach (var reference in projects)
            {
                cancel.ThrowIfCancellationRequested();
                var skeleton = skeletons.GetValue(reference.Compilation, referenced =>
                {
                    using (var stream = new MemoryStream())
                    {
                        var emitted = referenced.Emit(stream, options: new Microsoft.CodeAnalysis.Emit.EmitOptions(metadataOnly: true), cancellationToken: cancel);
                        return new Skeleton { Image = emitted.Success ? ImmutableArray.Create(stream.ToArray()) : default };
                    }
                });
                if (skeleton.Image.IsDefault) return null;
                compilation = compilation.ReplaceReference(reference, MetadataReference.CreateFromImage(skeleton.Image, reference.Properties));
            }
            return compilation;
        }

        static void Analyze(CompilationAnalysisContext context)
        {
            var compilation = context.Compilation;
            // Purr's API itself is what game code compiles against, not game code, nor are the package's assemblies
            if (!GameCode.MayHold(compilation)) return;
            // Purr's API as Unity's compile has it, by its DLL: before anything asks what is Purr's (GameCode.IsPurrs)
            compilation = AsUnityCompiles(compilation, context.CancellationToken);
            // A referenced project whose declarations don't compile: its own errors say what to fix
            if (compilation == null) return;
            var output = UnityCompile.OutputPath(context.Options.AdditionalFiles, compilation);
            void Write(string purr, string map, string hints, string facts, string none)
            {
                var lowering = new Lowering(new[] { purr, map, hints, facts, none }.Select(text => text == null ? null : new UTF8Encoding(false).GetBytes(text)).ToArray());
                var key = UnityCompile.KeyIn(compilation);
                if (key != null) KeptLowerings.Keep(compilation.AssemblyName, key, lowering);
                if (!UnityCompile.IsHeld(context.Options.AdditionalFiles)) lowering.Write(output.Substring(0, output.Length - Path.GetExtension(output).Length), key);
            }
            // An assembly with no Purr in it is plain C#: nothing to say, and no Purr of it (a file an earlier compile
            // wrote, from Purr code since taken out, goes). Its <assembly>.none says so: one with no file at all is one the
            // editor doesn't know the Purr of (PurrCSharp.cs). Unity runs this for every assembly that references
            // PurrNet.Cheetah.Api through others too (Assembly-CSharp, referencing a game's assembly).
            var simulated = GameCode.SimulatedTrees(compilation, context.CancellationToken);
            if (simulated == null)
            {
                foreach (var use in Lowerer.PlainClockUses(compilation, context.CancellationToken))
                    context.ReportDiagnostic(Diagnostic.Create(DescriptorOf("PCS0588"), Within(context.Compilation, use.Key), use.Value));
                // ...but for what it uses of the game's that is [Dev] (a HUD's cheat menu): a release build has none
                foreach (var use in Lowerer.PlainDevUses(compilation, context.CancellationToken))
                    context.ReportDiagnostic(Diagnostic.Create(DescriptorOf("PCS0599"), Within(context.Compilation, use.Key), use.Value));
                if (output == null) return;
                Write(null, null, null, null, "");
                return;
            }
            LoweringResult result = null;
            try
            {
                // Unity's compile: the generator began it, and it is done or nearly (BegunLowering)
                var begun = BegunLowering.Of(compilation, simulated);
                result = begun?.Result(context.CancellationToken);
                // C#'s own errors, unless they are of what another generator wrote since
                if (begun != null && (result == null || result.HasCSharpError) && !begun.WithOthers(compilation)) return;
                if (result == null || result.HasCSharpError) result = Lowered(ref compilation, simulated, UnityCompile.Root(context.Options.AdditionalFiles, output), context.CancellationToken);
            }
            catch (Exception e) when (!(e is OperationCanceledException))
            {
                context.ReportDiagnostic(Diagnostic.Create(byNumber[999], Location.None,
                    $"Compiling {compilation.AssemblyName} for the simulation failed with {e.GetType().Name}: {e.Message.TrimEnd('.')}. Report this bug with the C# that causes it."));
                return;
            }
            if (result == null) return;
            Say(context, compilation, result);
            // A file only from code that lowers (a hint is no error): until it does, purr builds the last that did, as
            // the editor's game keeps its last build
            if (output != null && !result.Failed)
            {
                // A file is named from the project's folder in each of these (`Assets/Scripts/Player.cs`): a project
                // moved or renamed keeps its Library, and Unity compiles none of it again
                string project = UnityCompile.Root(context.Options.AdditionalFiles, output);
                string InProject(string path)
                {
                    string full = Path.GetFullPath(Path.Combine(project, path)).Replace('\\', '/');
                    return full.StartsWith(project, StringComparison.OrdinalIgnoreCase) ? full.Substring(project.Length) : full;
                }
                // The hints are that a method is kept on one thread, for what has the schedule to hold them to it
                // (LoweringResult.ThreadHints), their files as the map names them. The facts are what Unity's side needs of
                // each simulated identity: none where the assembly has no identity
                Write(result.Purr, LineMap.Of(result, "unity", InProject), result.ThreadHints(InProject), result.Identities(InProject), null);
            }
        }

        // The compilation lowered as it is; null where its C# has errors. `project` is Unity's project folder, where its
        // compile writes the assembly's Purr
        static LoweringResult Lowered(ref Compilation compilation, HashSet<SyntaxTree> simulated, string project, CancellationToken cancel)
        {
            // Everything from here asks a copy of the compilation, never the compiler's own. The one an analyzer is
            // handed tells the compiler of each symbol it finishes, and by now has promised to tell it of no more:
            // GetDiagnostics on it compiles the method bodies again, and one more symbol told ends csc itself
            // ("Cannot enqueue data after PromiseNotToEnqueue", a quarter of the compiles of a project of one
            // script). The copy has the same trees and references and tells nobody.
            compilation = compilation.Clone();
            // C#'s own errors come first, as they do in purr-cs: the lowering reads a compilation that binds.
            // Ask only what the lowering needs: parse and declaration errors across the assembly (no method bodies),
            // and method-body errors only on trees that hold simulated code (plus any reached helper's span inside
            // Lowerer), avoiding a second bind of every plain MonoBehaviour in the assembly.
            if (GameCode.HasSimulatedErrors(compilation, simulated, out var checkedPaths, out var models, cancel)) return null;
            // In a Unity project: what every assembly's code shares (the tags' components) is the build's to declare
            // ...and so are a Unity project's Input Manager's names. A Godot project's Input Map is read here
            string inputMap = Lowerer.DetectHost(compilation) == SimulationHost.Godot ? GodotProjectFile.Text(compilation.SyntaxTrees.Select(t => t.FilePath)) : null;
            var result = Lowerer.Lower(compilation, project, true, inputMap, checkedPaths, models, null, cancel);
            return result.HasCSharpError ? null : result;
        }

        static void Say(CompilationAnalysisContext context, Compilation compilation, LoweringResult result)
        {
            // A hint only the whole game decides is said where this analysis was handed the last build's schedule
            // and it holds the hint (an IDE's); with none to ask it is not said, and is written beside the Purr
            // (Hints) for the editor, which has the schedule after each build. What the C# alone decides is said
            // as it always was, whatever a schedule of an earlier build says of its method.
            // ...and so are the uses of a reference nothing tested, which purrc finds in the whole game (UntestedUses)
            var schedule = Schedule(context.Options, context.CancellationToken);
            string asOf = schedule != null && Lowerer.DetectHost(compilation) == SimulationHost.Godot ? AsOfLastBuildInGodot : AsOfLastBuild;
            foreach (var d in result.Diagnostics.Concat(schedule?.Untested.In(compilation.SyntaxTrees, context.CancellationToken) ?? Enumerable.Empty<LoweringDiagnostic>()))
            {
                var message = d.Summary;
                if (d.AsksSchedule || d.Id == UntestedUses.Id)
                {
                    if (schedule == null || d.AsksSchedule && !schedule.Holds(d)) continue;
                    message += asOf;
                }
                var rule = DescriptorOf(d.Id);
                if (d.Summary != d.Message)
                {
                    // Keep examples available in the expanded diagnostic. Never parse or truncate a sentence
                    // to make the tooltip, and never let a wording change hide an IDE quick fix.
                    rule = new DiagnosticDescriptor(rule.Id, rule.Title, rule.MessageFormat, rule.Category,
                        rule.DefaultSeverity, rule.IsEnabledByDefault, description: d.Message);
                }
                context.ReportDiagnostic(Diagnostic.Create(rule, Within(compilation, d.Location), message));
            }
        }

        // A schedule's text read once, whatever number of analyses are handed it: an IDE analyses again at each
        // change of the code, and the file's text is the same object until the file is written again
        static readonly ConditionalWeakTable<SourceText, ScheduleHold> schedules = new ConditionalWeakTable<SourceText, ScheduleHold>();

        // The schedule of the game's last build, where this analysis was handed its file and the file has one
        // (it is empty until the project's first build): null otherwise
        internal static ScheduleHold Schedule(AnalyzerOptions options, CancellationToken cancel)
        {
            if (options == null) return null;
            foreach (var file in options.AdditionalFiles)
            {
                var path = file.Path ?? "";
                if (!path.EndsWith(ScheduleFile, StringComparison.OrdinalIgnoreCase)) continue;
                if (path.Length > ScheduleFile.Length && path[path.Length - ScheduleFile.Length - 1] != '/' && path[path.Length - ScheduleFile.Length - 1] != '\\') continue;
                var text = file.GetText(cancel);
                if (text == null || text.Length == 0) return null;
                var read = schedules.GetValue(text, t => ScheduleHold.Read(t.ToString()));
                return read.Systems > 0 || read.Untested.Any ? read : null;
            }
            return null;
        }

        static DiagnosticDescriptor DescriptorOf(string id)
        {
            if (id != null && id.Length == 7 && id.StartsWith("PCS", StringComparison.Ordinal) && int.TryParse(id.Substring(3), out var n) && n >= 0 && n < Ids)
                return byNumber[n];
            if (id != null && id.Length == 7 && id.StartsWith("PGC", StringComparison.Ordinal) && int.TryParse(id.Substring(3), out var gn) && gn >= 0 && gn < GodotIds)
                return godotByNumber[gn];
            return byNumber[999];
        }

        // A diagnostic's place must be in a tree of the compilation; one elsewhere is said with no place
        static Location Within(Compilation compilation, Location location) =>
            location != null && location.IsInSource && compilation.ContainsSyntaxTree(location.SourceTree) ? location : Location.None;
    }
}
