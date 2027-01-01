// The analyzer the package ships (unity/dev.purrnet.cheetah/Runtime/Api/Analyzer), run as an IDE runs it: on a
// compilation, with the schedule of the game's last build handed to it as an additional file, or with none. What it
// says of tests/identity-places-asked is held for each: the hints the C# alone decides always, and a hint only the
// whole game decides (PCS0900, and PCS0902 and PCS0908 of a place in the world, which ask since a method that changes
// its own transform can keep its threads) only where the schedule handed keeps its method on one thread for that
// reason, at the line the code has now, whatever the schedule's age. No IDE is run: this is what a test can hold outside one.
//
// The DLL is loaded as a compiler loads it, by its file, so what is tested is what Unity and the IDEs are given
// (purr_csharp_analyzer_fresh says whether it is built from the sources as they are).

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Diagnostics;
using Microsoft.CodeAnalysis.Text;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    // A file as a compile hands one to its analyzers
    sealed class Handed : AdditionalText
    {
        readonly SourceText text;

        public Handed(string path, string text)
        {
            Path = path;
            this.text = SourceText.From(text);
        }

        public override string Path { get; }

        public override SourceText GetText(CancellationToken cancellationToken = default) => text;
    }

    const string ScheduleFileName = "PurrNet.Cheetah.schedule.txt";
    const string AsOfLastBuild = "(From the last build in the Unity editor.)";

    static List<string> AnalyzerHints(string dll, string folder, string purrc)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
        {
            problems.Add($"no analyzer at `{dll}`: build it with `node compiler/csharp/Analyzer/build.mjs`");
            return problems;
        }
        if (purrc == null)
        {
            problems.Add("the analyzer's hints need --purrc, whose schedule they are held to");
            return problems;
        }
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out var trees, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var compilation = lowered;
        // purrc's own schedule of the game, as the package writes it for an IDE (Editor/PurrIde.cs): a line a system
        var built = ScheduleFile(purrc, result, null, null);
        if (built == null)
        {
            problems.Add("purrc gave no schedule of the fixture");
            return problems;
        }
        // ...and after them a line a use of a reference nothing tested
        var untested = string.Concat(UntestedLines(built).Select(line => line + "\n"));
        var schedule = string.Concat(Systems(built).Select(s => s.Purr + "\t" + s.Threads + "\n")) + untested;
        var type = Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer");
        if (type == null || (string)type.GetField("ScheduleFile")?.GetValue(null) != ScheduleFileName)
        {
            problems.Add($"`{dll}` has no PurrAnalyzer that takes `{ScheduleFileName}`: build it with `node compiler/csharp/Analyzer/build.mjs`");
            return problems;
        }
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(type);

        // The hints that are warnings, which Unity's Console shows: the code won't do what it reads as
        foreach (var d in analyzer.SupportedDiagnostics.Where(d => LoweringDiagnostic.IsHintId(d.Id)))
            if (d.DefaultSeverity != (d.Id is "PCS0601" or "PCS0944" or "PCS0946" or "PCS0947" or "PCS0948" ? DiagnosticSeverity.Warning : DiagnosticSeverity.Info))
                problems.Add($"{d.Id} is {d.DefaultSeverity}");

        // What the analyzer says of `of` with `files` handed to it: each hint as `ID file:line`, in the files' order
        List<Diagnostic> all(Compilation of, params AdditionalText[] files)
        {
            var options = new AnalyzerOptions(ImmutableArray.Create(files));
            return of.WithAnalyzers(ImmutableArray.Create(analyzer), options).GetAnalyzerDiagnosticsAsync().Result
                .OrderBy(d => d.Location.GetLineSpan().Path, StringComparer.Ordinal).ThenBy(d => d.Location.GetLineSpan().StartLinePosition.Line).ToList();
        }
        string said(Compilation of, params AdditionalText[] files) =>
            string.Join(" ", all(of, files).Select(d => $"{d.Id} {Path.GetFileName(d.Location.GetLineSpan().Path)}:{d.Location.GetLineSpan().StartLinePosition.Line + 1}"));
        void same(string what, string got, string expected)
        {
            if (got != expected)
                problems.Add($"{what}: said `{got}`, expected `{expected}`");
        }

        // (PCS0938: `next` is changed with no test that it names a drifter, the turret's place read with none, and the
        // turret put under a `hull` nothing tested, each as purrc found it)
        const string decided = "PCS0906 Drifter.cs:16";
        const string held = "PCS0906 Drifter.cs:16 PCS0938 Drifter.cs:16 PCS0902 Hull.cs:29 PCS0938 Hull.cs:29 PCS0900 Link.cs:22 PCS0900 Link.cs:30 PCS0908 Link.cs:36 PCS0938 Turret.cs:17";
        string path = Path.Combine(Path.GetFullPath(folder), "Library", "Purr", "ide", ScheduleFileName);

        // Handed nothing (a project whose IDE files were written before the package handed the file, or any compile
        // that is no IDE's): what the C# alone decides, and nothing of what only the whole game does
        same("handed no file", said(compilation), decided);
        // Handed the file before the project's first build, which is empty: the same
        same("handed an empty file", said(compilation, new Handed(path, "")), decided);
        // Handed the last build's schedule: the hints it holds too, each at its line, and none it frees (Hull.cs:10
        // and Turret.cs:21, whose methods run across threads: the turret's since its reference says the class it
        // is put under; and Hull.cs:18 and Hull.cs:21, the hull's `forward` and `rotation` beside a change of its own
        // transform, which nothing is above) or keeps on one thread for another reason (Drifter.cs:17). The three kinds
        // it holds: a place written (Link.cs:22, Link.cs:30), another entity's place read (Hull.cs:29) and a direction
        // in the world's space read by a link under a link (Link.cs:36)
        same("handed the build's schedule", said(compilation, new Handed(path, schedule)), held);
        same("handed it by a path with the other slashes", said(compilation, new Handed(path.Replace('\\', '/'), schedule)), held);
        // A file of another name is none of the analyzer's, whatever it holds
        same("handed the schedule under another name", said(compilation, new Handed(Path.Combine(folder, "schedule.txt"), schedule), new Handed(Path.Combine(folder, "Other" + ScheduleFileName), schedule)), decided);
        // A held hint says it is the last build's; what the C# decides does not
        foreach (var d in all(compilation, new Handed(path, schedule)))
        {
            bool marked = d.GetMessage().EndsWith(AsOfLastBuild, StringComparison.Ordinal);
            string key = $"{d.Id} {Path.GetFileName(d.Location.GetLineSpan().Path)}:{d.Location.GetLineSpan().StartLinePosition.Line + 1}";
            if (marked != !decided.Split(" PCS").Select((part, at) => at == 0 ? part : "PCS" + part).Contains(key))
                problems.Add($"{d.Id} at line {d.Location.GetLineSpan().StartLinePosition.Line + 1} {(marked ? "says" : "doesn't say")} it is of the last build's schedule: `{d.GetMessage()}`");
            if (d.Severity != DiagnosticSeverity.Info)
                problems.Add($"{d.Id} is {d.Severity}, and a hint is a message");
        }

        // An older build's schedule, of a game that has changed since. It ran everything across threads: nothing
        // is said of what it frees, and what the C# alone decides is said still (an old schedule takes none away)
        var across = string.Concat(Systems(built).Select(s => s.Purr + "\t\n"));
        same("handed a schedule that frees every method", said(compilation, new Handed(path, across)), decided);
        // ...and one whose methods all run across threads has the untested uses still
        same("handed the untested uses alone", said(compilation, new Handed(path, untested)), "PCS0906 Drifter.cs:16 PCS0938 Drifter.cs:16 PCS0938 Hull.cs:29 PCS0938 Turret.cs:17");
        // It didn't have the method yet (`Drift` is new since that build): nothing is said of the method until a build knows it
        var before = schedule.Replace("Link_Drift", "Link_Other");
        same("handed a schedule from before a method was written", said(compilation, new Handed(path, before)), held.Replace(" PCS0900 Link.cs:22", ""));
        // The code has changed since the build. Three lines were typed above the class: each hint is at the line the
        // code has now, never at the line it had when the schedule was written
        var link = trees.Single(t => Path.GetFileName(t.FilePath) == "Link.cs");
        Compilation with(string text) => compilation.ReplaceSyntaxTree(link, CSharpSyntaxTree.ParseText(text, (CSharpParseOptions)link.Options, link.FilePath));
        var linkText = link.GetText().ToString();
        same("after three lines were typed above", said(with("\n\n\n" + linkText), new Handed(path, schedule)), held.Replace("Link.cs:22", "Link.cs:25").Replace("Link.cs:30", "Link.cs:33").Replace("Link.cs:36", "Link.cs:39"));
        // The line was fixed as the hint says: it is gone at once, though the schedule still keeps the method on one thread
        const string wrote = "void Drift() => transform.position += push;";
        if (!linkText.Contains(wrote))
            problems.Add($"the fixture's Link.cs no longer has `{wrote}`");
        same("after the line was fixed", said(with(linkText.Replace(wrote, "void Drift() => transform.localPosition += push;")), new Handed(path, schedule)), held.Replace(" PCS0900 Link.cs:22", ""));

        // A reference's test is written, and a line put in its method above the use: it is gone at once, and a line changed
        // in another method leaves it
        var drifter = trees.Single(t => Path.GetFileName(t.FilePath) == "Drifter.cs");
        Compilation drifting(string was, string now)
        {
            var text = drifter.GetText().ToString();
            if (!text.Contains(was))
                problems.Add($"the fixture's Drifter.cs no longer has `{was}`");
            return compilation.ReplaceSyntaxTree(drifter, CSharpSyntaxTree.ParseText(text.Replace(was, now), (CSharpParseOptions)drifter.Options, drifter.FilePath));
        }
        var drift = new Handed(path, schedule);
        same("after a reference was tested", said(drifting("        next.pushed += 1;", "        if (next == null) return;\n        next.pushed += 1;"), drift),
            held.Replace("Drifter.cs:16", "Drifter.cs:17").Replace(" PCS0938 Drifter.cs:17", ""));
        same("after a line above the method changed", said(drifting("    public Vector3 step;", "    public Vector3 step;\n    public int more;"), drift), held.Replace("Drifter.cs:16", "Drifter.cs:17"));

        // What handing the file costs an analysis: the same compilation analysed with it and without, turn about,
        // and the reading of a large schedule's text (once for each text an IDE hands, however often it analyses)
        var file = new Handed(path, schedule);
        var plain = new List<double>();
        var given = new List<double>();
        for (int round = 0; round < 12; round++)
        {
            var clock = Stopwatch.StartNew();
            all(compilation);
            plain.Add(clock.Elapsed.TotalMilliseconds);
            clock.Restart();
            all(compilation, file);
            given.Add(clock.Elapsed.TotalMilliseconds);
        }
        var large = string.Concat(Enumerable.Range(0, 1000).Select(i =>
            $"S{i}\t{(i % 3 == 0 ? "on one thread: it changes Transform, and one of its entities can be above another" : "")}\n"));
        var reading = new List<double>();
        for (int round = 0; round < 7; round++)
        {
            var clock = Stopwatch.StartNew();
            int systems = ScheduleHold.Read(large).Systems;
            reading.Add(clock.Elapsed.TotalMilliseconds);
            if (systems != 1000)
                problems.Add($"a schedule of 1000 systems was read as one of {systems}");
        }
        string spread(List<double> times) => $"{times.Min():0.00} to {times.Max():0.00} ms, middle {times.OrderBy(t => t).ElementAt(times.Count / 2):0.00}";
        Console.WriteLine($"[measured] the analyzer on the fixture (5 files, 9 methods), 12 analyses each: with no file {spread(plain)}; handed the schedule {spread(given)}");
        Console.WriteLine($"[measured] reading a schedule of 1,000 systems ({large.Length / 1024} KiB), 7 times: {spread(reading)}");
        return problems;
    }

    // A method the simulation calls ([Simulate], [View], [On<T>], [OnChanged], [Command], [ShouldPredict]) is never called by the game's C#:
    // the analyzer's UnusedSuppressor takes IDE0051 ("private member is unused") off it, as Visual Studio and VS Code would
    // report it, and off no other method: a [ViewCall] and a [Worker] are called by the game's code. IDE0051's own
    // analyzer is the IDE's, so a stand-in reports it of every private method here. Rider reads MeansImplicitUse on the
    // attribute, so those six have it and no other does. Every attribute the API gives a method is in one of the two
    // lists below: a new one is put in the one it belongs to.
#pragma warning disable RS1036 // a test's stand-in, never shipped
    [DiagnosticAnalyzer(LanguageNames.CSharp)]
    sealed class UnusedEverywhere : DiagnosticAnalyzer
    {
#pragma warning disable RS2008 // the IDE's id, stood in for: no release of ours tracks it
        static readonly DiagnosticDescriptor rule = new DiagnosticDescriptor("IDE0051", "Remove unused private members", "Private member '{0}' is unused", "CodeQuality", DiagnosticSeverity.Hidden, true);
#pragma warning restore RS2008
        public override ImmutableArray<DiagnosticDescriptor> SupportedDiagnostics => ImmutableArray.Create(rule);
        public override void Initialize(AnalysisContext context)
        {
            context.ConfigureGeneratedCodeAnalysis(GeneratedCodeAnalysisFlags.None);
            context.EnableConcurrentExecution();
            context.RegisterSymbolAction(c =>
            {
                if (c.Symbol is IMethodSymbol m && m.MethodKind == MethodKind.Ordinary && m.DeclaredAccessibility == Accessibility.Private)
                    c.ReportDiagnostic(Diagnostic.Create(rule, m.Locations[0], m.Name));
            }, SymbolKind.Method);
        }
    }

#pragma warning restore RS1036

    static List<string> AnalyzerUnused(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems; // (AnalyzerHints has said so)
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var type = Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.UnusedSuppressor");
        if (type == null)
        {
            problems.Add($"`{dll}` has no UnusedSuppressor: build it with `node compiler/csharp/Analyzer/build.mjs`");
            return problems;
        }
        const string text = @"using PurrNet.Cheetah;
public class Called : SimulatedIdentity
{
    bool up;
    [Simulate] void Ticked() { }
    [View] void Shown() { }
    [On<Events.Spawned>] void Heard() { }
    [On<Events.Spawned>, Local] void HeardHere() { }
    [OnChanged(nameof(up))] void Changed() { }
    [OnChanged(nameof(up)), Local] void ChangedHere() { }
    [Command] void Sent() { }
    [ShouldPredict] bool Asked(PlayerID player) => up;
    [ViewCall] void Played() { }
    [Worker] static PurrTask Worked() => default;
    void Unused() { }
}
";
        var compilation = lowered.AddSyntaxTrees(CSharpSyntaxTree.ParseText(text, (CSharpParseOptions)lowered.SyntaxTrees.First().Options, Path.Combine(folder, "Called.cs")));
        var options = new CompilationWithAnalyzersOptions(new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty), null, false, false, true);
        var said = compilation.WithAnalyzers(ImmutableArray.Create<DiagnosticAnalyzer>(new UnusedEverywhere(), (DiagnosticAnalyzer)Activator.CreateInstance(type)), options)
            .GetAnalyzerDiagnosticsAsync().Result.Where(d => d.Id == "IDE0051" && Path.GetFileName(d.Location.GetLineSpan().Path) == "Called.cs")
            .OrderBy(d => d.Location.SourceSpan.Start).Select(d => $"{d.GetMessage().Split('\'')[1]}{(d.IsSuppressed ? " suppressed" : "")}");
        var got = string.Join(", ", said);
        const string expected = "Ticked suppressed, Shown suppressed, Heard suppressed, HeardHere suppressed, Changed suppressed, ChangedHere suppressed, Sent suppressed, Asked suppressed, Played, Worked, Unused";
        if (got != expected)
            problems.Add($"IDE0051 with the analyzer's suppressor: `{got}`, expected `{expected}`");

        const string calls = "Command OnChanged On`1 ShouldPredict Simulate View";
        const string doesnt = "After After`1 Before Before`1 Channel Dev Local Native NativeName Secret Stage Unordered Verified ViewCall With WithOwnership With`1 Without WithoutOwnership Without`1 Worker";
        var given = compilation.GetTypeByMetadataName("PurrNet.Cheetah.SimulateAttribute").ContainingNamespace.GetTypeMembers()
            .Where(t => t.GetAttributes().Any(a => a.AttributeClass.Name == nameof(AttributeUsageAttribute) && ((AttributeTargets)a.ConstructorArguments[0].Value & AttributeTargets.Method) != 0)).ToList();
        string listed(bool used) => string.Join(" ", given.Where(t => t.GetAttributes().Any(a => a.AttributeClass.ToDisplayString() == "JetBrains.Annotations.MeansImplicitUseAttribute") == used)
            .Select(t => t.MetadataName.Replace("Attribute", "")).OrderBy(n => n, StringComparer.Ordinal));
        if (listed(true) != calls)
            problems.Add($"the method attributes with MeansImplicitUse, for Rider: `{listed(true)}`, expected `{calls}`");
        if (listed(false) != doesnt)
            problems.Add($"the method attributes without it: `{listed(false)}`, expected `{doesnt}`. Does the simulation call a method with a new one? Then it needs MeansImplicitUse, and UnusedSuppressor needs it too");
        return problems;
    }

    // The coroutine's hint (PCS0915) asks too: whether a method that starts a task is kept on one thread is the
    // schedule's to say, and the day it no longer is, the hint goes with no change here. tests/identity-coroutine-reach
    // starts coroutines that take the match. Held to its schedule as an IDE is handed it: the hint at each start with it,
    // none without, and none where the schedule frees the method or keeps it for another reason.
    static List<string> AnalyzerStarts(string dll, string folder, string purrc)
    {
        var problems = new List<string>();
        if (!File.Exists(dll) || purrc == null)
            return problems; // (AnalyzerHints has said so)
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var compilation = lowered;
        var built = ScheduleFile(purrc, result, null, null);
        if (built == null)
        {
            problems.Add($"purrc gave no schedule of `{folder}`");
            return problems;
        }
        string handed(Func<string, string> threads) => string.Concat(Systems(built).Select(s => s.Purr + "\t" + threads(s.Threads) + "\n"));
        var schedule = handed(kept => kept);
        const string keeps = "on one thread: it changes text or lists and starts tasks";
        if (!schedule.Contains("\t" + keeps))
            problems.Add($"purrc's schedule of `{Path.GetFileName(folder)}` no longer has `{keeps}`, which this test is about:\n{schedule}");
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        string path = Path.Combine(Path.GetFullPath(folder), "Library", "Purr", "ide", ScheduleFileName);
        // Each coroutine hint the analyzer gives with `text` as the schedule handed (null: no file), as `file:line`
        string starts(string text)
        {
            var files = text == null ? ImmutableArray<AdditionalText>.Empty : ImmutableArray.Create<AdditionalText>(new Handed(path, text));
            var all = compilation.WithAnalyzers(ImmutableArray.Create(analyzer), new AnalyzerOptions(files)).GetAnalyzerDiagnosticsAsync().Result;
            foreach (var d in all.Where(d => d.Id == "PCS0915" && !d.GetMessage().EndsWith(AsOfLastBuild, StringComparison.Ordinal)))
                problems.Add($"PCS0915 at line {d.Location.GetLineSpan().StartLinePosition.Line + 1} doesn't say it is of the last build's schedule: `{d.GetMessage()}`");
            return string.Join(" ", all.Where(d => d.Id == "PCS0915").Select(d => d.Location.GetLineSpan())
                .OrderBy(at => at.Path, StringComparer.Ordinal).ThenBy(at => at.StartLinePosition.Line)
                .Select(at => $"{Path.GetFileName(at.Path)}:{at.StartLinePosition.Line + 1}"));
        }
        void same(string what, string got, string expected)
        {
            if (got != expected)
                problems.Add($"{what}: said `{got}`, expected `{expected}`");
        }

        const string held = "Burner.cs:20 Burner.cs:21 Burner.cs:22 Burner.cs:53 Burner.cs:67";
        same("a game that starts coroutines, handed no file", starts(null), "");
        same("...handed the build's schedule", starts(schedule), held);
        // The schedule of a compiler that keeps such a method on its threads
        same("...handed a schedule that keeps the methods on their threads", starts(handed(kept => kept.StartsWith(keeps, StringComparison.Ordinal) ? "" : kept)), "");
        // ...and of a game where another thing keeps the method on one thread: the hint is not that thing's
        same("...handed a schedule that gives another reason", starts(schedule.Replace(keeps, "on one thread: it changes the singleton Score")), "");
        return problems;
    }

    // The analyzer checks C# errors only on trees that hold simulated code and on reached declarations, not on
    // unrelated plain C# bodies (which avoids double-binding the rest of the assembly):
    // 1. A C# error inside a simulated file stops lowering (no PCS error reported).
    // 2. A C# error inside a reached plain helper method stops lowering (no PCS error reported).
    // 3. A C# error inside an unreached plain method body does not stop the analyzer from checking simulated code.
    // 4. A reached helper being typed, whose locals are read before they have a value, is a C# error too, and no endless walk.
    static List<string> AnalyzerCSharpErrors(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var parse = (CSharpParseOptions)lowered.SyntaxTrees.First().Options;
        var emptyOptions = new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty);

        List<string> pcs(Compilation of) =>
            of.WithAnalyzers(ImmutableArray.Create(analyzer), emptyOptions).GetAnalyzerDiagnosticsAsync().Result
                .Where(d => d.Id.StartsWith("PCS", StringComparison.Ordinal))
                .Select(d => d.Id).OrderBy(id => id, StringComparer.Ordinal).ToList();

        // A simulated class with both a PCS refusal (PCS0013: System.DateTime.Now) and a C# error in its own body:
        // the C# error must silence PCS diagnostics.
        const string simBroken = @"using PurrNet.Cheetah;
public class SimBroken : SimulatedIdentity
{
    [Simulate] void Step() { var t = System.DateTime.Now; MissingSymbol(); }
}
";
        var withSimError = lowered.AddSyntaxTrees(CSharpSyntaxTree.ParseText(simBroken, parse, Path.Combine(folder, "SimBroken.cs")));
        var simIds = pcs(withSimError);
        if (simIds.Count != 0)
            problems.Add($"C# error in simulated tree should stop PCS diagnostics, got: {string.Join(", ", simIds)}");

        // A simulated class calling a plain static helper whose body has a C# error: the lowering reaches that helper
        // and must notice its C# error and suppress PCS diagnostics.
        const string plainHelper = @"public static class PlainHelper
{
    public static int Compute(int x) => MissingHelperSymbol(x);
}
";
        const string simCaller = @"using PurrNet.Cheetah;
public class SimCaller : SimulatedIdentity
{
    public int v;
    [Simulate] void Step() { var t = System.DateTime.Now; v = PlainHelper.Compute(v); }
}
";
        var withHelperError = lowered.AddSyntaxTrees(
            CSharpSyntaxTree.ParseText(plainHelper, parse, Path.Combine(folder, "PlainHelper.cs")),
            CSharpSyntaxTree.ParseText(simCaller, parse, Path.Combine(folder, "SimCaller.cs")));
        var helperIds = pcs(withHelperError);
        if (helperIds.Count != 0)
            problems.Add($"C# error in reached plain helper should stop PCS diagnostics, got: {string.Join(", ", helperIds)}");

        // A local that is its own value, and two that are each other's, as a line half typed has them
        const string halfHelper = @"using System.Collections.Generic; using UnityEngine; public static class HalfHelper
{
    public static void Mark(HalfCaller its) { its.v = 1; }
    public static void Do(HalfCaller by)
    {
        HalfCaller one = one; Mark(one);
        void Take(HalfCaller its) { HalfCaller two = three; HalfCaller three = two; Mark(two); }
        Take(by);
        Transform at = at; at.position = Vector3.zero;
        GameObject thing = thing; thing.SetActive(false);
        List<HalfCaller> all = all; foreach (var each in all) Mark(each);
        Collider hit = hit; if (hit != null && hit.gameObject == thing) Mark(by);
    }
}
";
        const string halfCaller = @"using PurrNet.Cheetah;
public class HalfCaller : SimulatedIdentity
{
    public int v;
    public HalfCaller other;
    [Simulate] void Step() { var t = System.DateTime.Now; HalfHelper.Do(other); }
}
";
        var halfIds = pcs(lowered.AddSyntaxTrees(
            CSharpSyntaxTree.ParseText(halfHelper, parse, Path.Combine(folder, "HalfHelper.cs")),
            CSharpSyntaxTree.ParseText(halfCaller, parse, Path.Combine(folder, "HalfCaller.cs"))));
        if (halfIds.Count != 0)
            problems.Add($"a reached helper with locals read before they have a value should stop PCS diagnostics, got: {string.Join(", ", halfIds)}");

        // An unrelated plain class with a C# error inside its method body: the analyzer does not bind unrelated plain
        // bodies, so valid simulated code in the same compilation is still analyzed.
        const string unrelatedPlain = @"public class UnrelatedPlain
{
    public void Broken() { DoesNotExistAnywhere(); }
}
";
        var withUnrelatedError = lowered.AddSyntaxTrees(CSharpSyntaxTree.ParseText(unrelatedPlain, parse, Path.Combine(folder, "UnrelatedPlain.cs")));
        var unrelatedIds = pcs(withUnrelatedError);
        if (!unrelatedIds.Contains("PCS0906"))
            problems.Add($"C# error in unrelated plain method body should not prevent analyzing simulated trees, got: {string.Join(", ", unrelatedIds)}");

        return problems;
    }

    // An IDE (Rider, Visual Studio) references PurrNet.Cheetah.Api by its project, whose symbols carry source, where
    // Unity's compile references its DLL: the analyzer says the same of the game either way, and never PCS0999 (a method
    // of Purr's API, `PurrRigidbody.AddForce`, was taken for a game's helper and its tree asked of the game's compilation)
    static List<string> AnalyzerReferencedProject(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var options = new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty);
        List<string> said(Compilation of) =>
            of.WithAnalyzers(ImmutableArray.Create(analyzer), options).GetAnalyzerDiagnosticsAsync().Result
                .Where(d => d.Id.StartsWith("PCS", StringComparison.Ordinal))
                .Select(d => $"{d.Id} {Path.GetFileName(d.Location.GetLineSpan().Path)}:{d.Location.GetLineSpan().StartLinePosition.Line + 1}")
                .OrderBy(k => k, StringComparer.Ordinal).ToList();

        // The API's sources as the package has them, compiled as PurrNet.Cheetah.Api.csproj compiles them
        var api = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "PurrNet.Cheetah.Api.dll"));
        var root = Path.GetFullPath(Path.Combine(folder, "..", "..", "..", ".."));
        var apiFolder = Path.Combine(root, "unity", "dev.purrnet.cheetah", "Runtime", "Api");
        var apiParse = new CSharpParseOptions(LanguageVersion.CSharp11, preprocessorSymbols: new[] { "PURR_UNITY_PHYSICS", "PURR_UNITY_PHYSICS2D", "PURR_UNITY_ANIMATION", "PURR_UNITY_VEHICLES" });
        var apiTrees = Directory.GetFiles(apiFolder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal)
            .Select(f => CSharpSyntaxTree.ParseText(File.ReadAllText(f), apiParse, f));
        // (the runtime's own list holds it too, beside purr-cs: every reference of that name goes)
        bool isApi(MetadataReference r) => r is PortableExecutableReference pe
            && string.Equals(Path.GetFileName(pe.FilePath ?? ""), Path.GetFileName(api), StringComparison.OrdinalIgnoreCase);
        // ...and the runner's, which the API's assembly doesn't reference in Unity either (RuntimeStubs.csproj)
        bool isRunner(MetadataReference r) => r is PortableExecutableReference pe
            && string.Equals(Path.GetFileName(pe.FilePath ?? ""), "PurrNet.Cheetah.Runtime.dll", StringComparison.OrdinalIgnoreCase);
        var others = lowered.References.Where(r => !isApi(r) && !isRunner(r)).ToList();
        if (others.Count == lowered.References.Count())
        {
            problems.Add("the fixture's compilation has no PurrNet.Cheetah.Api.dll to stand the project in for");
            return problems;
        }
        var project = CSharpCompilation.Create("PurrNet.Cheetah.Api", apiTrees, others,
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, allowUnsafe: true));
        var apiErrors = project.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).Take(3).ToList();
        if (apiErrors.Count > 0)
        {
            problems.Add($"the API's sources don't compile outside Unity: {string.Join("; ", apiErrors)}");
            return problems;
        }

        const string bounce = @"using PurrNet.Cheetah;
using UnityEngine;

public class BounceOnSpace : SimulatedIdentity
{
    [Simulate]
    void Bounce()
    {
        var rb = GetComponent<PurrRigidbody>();
        if (Input.GetKeyDown(KeyCode.Space))
            rb.AddForce(Vector3.up * 2, ForceMode.Impulse);
    }
}
";
        var game = lowered.AddSyntaxTrees(CSharpSyntaxTree.ParseText(bounce, (CSharpParseOptions)lowered.SyntaxTrees.First().Options, Path.Combine(folder, "BounceOnSpace.cs")));
        var byDll = said(game);
        var byProject = said(game.WithReferences(others.Append(project.ToMetadataReference())));
        if (byProject.Any(k => k.StartsWith("PCS0999", StringComparison.Ordinal)) || !byDll.SequenceEqual(byProject))
            problems.Add($"referencing the API's project the analyzer said `{string.Join(" ", byProject)}`, and its DLL `{string.Join(" ", byDll)}`");
        return problems;
    }

    // Unity's compile of an assembly at a language version without generic attributes (C# 9, as Unity 6000.0's is
    // unless a csc.rsp says otherwise) has the analyzer's DLL write the assembly's csc.rsp (LanguageVersionFile.cs): Assets'
    // for Unity's own assemblies, the .asmdef's folder's for another; one the project has is added to, and one that
    // names a language version is left as it is. Nothing is written at C# 11 or preview, or in a compile that isn't
    // Unity's (no project folder handed). Its generators write it, not its analyzer: the compiler ends its analyzers as
    // it finds the errors this is for, and the file was then written or not by how busy the machine was.
    static List<string> AnalyzerLanguageVersion(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var generators = Assembly.LoadFrom(Path.GetFullPath(dll)).GetTypes().Where(t => t.GetCustomAttribute<GeneratorAttribute>() != null)
            .Select(t => ((IIncrementalGenerator)Activator.CreateInstance(t)).AsSourceGenerator()).ToArray();
        var parse = (CSharpParseOptions)lowered.SyntaxTrees.First().Options;
        var project = Path.Combine(Path.GetTempPath(), "purr-cs-langversion-" + Guid.NewGuid().ToString("N"));
        string at(string path) => Path.Combine(project, path.Replace('/', Path.DirectorySeparatorChar));
        void put(string path, string text)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(at(path)));
            File.WriteAllText(at(path), text);
        }
        try
        {
            put("Assets/Game/Game.asmdef", "{ \"name\": \"Game\" }");
            put("Assets/Kept/Kept.asmdef", "{ \"name\": \"Kept\" }");
            put("Assets/Kept/csc.rsp", "-nowarn:0169");
            put("Assets/Chosen/Chosen.asmdef", "{ \"name\": \"Chosen\" }");
            put("Assets/Chosen/csc.rsp", "-langversion:10\n");
            put("Assets/New/New.asmdef", "{ \"name\": \"New\" }");
            put("Assets/Old/Old.asmdef", "{ \"name\": \"Old\" }");
            put("Assets/Old/csc.rsp", "-langversion:preview\n");
            // This harness's Roslyn has released C# 11, as Unity 6000.5 on does: the generator writes `11` by name
            var line = (int)LanguageVersion.Latest.MapSpecifiedToEffectiveVersion() >= 1100 ? "-langversion:11" : "-langversion:preview";
            // Unity's compile, of `assembly` with one script at `script` (from the project's folder, as Unity names it)
            void compile(string assembly, string script, LanguageVersion version, bool unity = true)
            {
                var tree = CSharpSyntaxTree.ParseText("public class Plain { }", parse.WithLanguageVersion(version), script);
                var of = lowered.RemoveAllSyntaxTrees().AddSyntaxTrees(tree).WithAssemblyName(assembly);
                var files = unity ? ImmutableArray.Create<AdditionalText>(new Handed(Path.Combine(project, "Temp", assembly + ".UnityAdditionalFile.txt"), project + "\n"))
                                  : ImmutableArray<AdditionalText>.Empty;
                CSharpGeneratorDriver.Create(generators, files, parse.WithLanguageVersion(version)).RunGenerators(of);
            }
            void holds(string what, string path, string expected)
            {
                var got = File.Exists(at(path)) ? File.ReadAllText(at(path)) : null;
                if (got != expected)
                    problems.Add($"{what}: {path} is {(got == null ? "not there" : $"`{got}`")}, expected {(expected == null ? "none" : $"`{expected}`")}");
            }
            compile("Assembly-CSharp", "Assets/Player.cs", LanguageVersion.CSharp9, unity: false);
            holds("an IDE's compile", "Assets/csc.rsp", null);
            compile("Assembly-CSharp", "Assets/Player.cs", LanguageVersion.CSharp9);
            holds("Unity's own assembly at C# 9", "Assets/csc.rsp", line + "\n");
            compile("Game", "Assets/Game/Deep/Player.cs", LanguageVersion.CSharp9);
            holds("an .asmdef's assembly at C# 9, from a script in a folder under it", "Assets/Game/csc.rsp", line + "\n");
            holds("...not in the script's own folder", "Assets/Game/Deep/csc.rsp", null);
            compile("Kept", "Assets/Kept/Player.cs", LanguageVersion.CSharp9);
            holds("an .asmdef's csc.rsp of other options", "Assets/Kept/csc.rsp", "-nowarn:0169\n" + line + "\n");
            compile("Chosen", "Assets/Chosen/Player.cs", LanguageVersion.CSharp9);
            holds("an .asmdef's csc.rsp that chose a language version", "Assets/Chosen/csc.rsp", "-langversion:10\n");
            compile("New", "Assets/New/Player.cs", LanguageVersion.Preview);
            holds("an assembly compiled at preview, with no csc.rsp of its own", "Assets/New/csc.rsp", null);
            // A project an older editor gave `preview`, opened where C# 11 is released: preview there is a later C#, in
            // every package too through Assets/csc.rsp, so both files move to 11 and keep their other options
            put("Assets/csc.rsp", "-nowarn:1\n-langversion:preview\n");
            compile("Old", "Assets/Old/Player.cs", LanguageVersion.Preview);
            holds("an older editor's preview in the assembly's csc.rsp", "Assets/Old/csc.rsp", "-langversion:11\n");
            holds("...and in Assets/csc.rsp, which every assembly reads", "Assets/csc.rsp", "-nowarn:1\n-langversion:11\n");
            compile("New", "Assets/New/Player.cs", (LanguageVersion)1100);
            holds("an assembly compiled at C# 11", "Assets/New/csc.rsp", null);
        }
        finally
        {
            try { Directory.Delete(project, true); } catch (IOException) { }
        }
        // What the generator writes on a compiler without a released C# 11 (Unity 6000.0 to 6000.4, Roslyn 4.3.1), which
        // this harness can't be: the same functions, told so
        var file = Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.LanguageVersionFile");
        object call(string name, params object[] args) =>
            file.GetMethod(name, BindingFlags.Static | BindingFlags.NonPublic | BindingFlags.Public).Invoke(null, args);
        void same(string what, object got, object expected)
        {
            if (!Equals(got, expected)) problems.Add($"{what}: `{got ?? "null"}`, expected `{expected ?? "null"}`");
        }
        same("the option without a released C# 11", call("LineFor", false), "-langversion:preview");
        same("the option with a released C# 11", call("LineFor", true), "-langversion:11");
        same("an empty csc.rsp without a released C# 11", call("WithLine", "", false), "-langversion:preview\n");
        same("a csc.rsp of other options", call("WithLine", "-nowarn:1", true), "-nowarn:1\n-langversion:11\n");
        same("a csc.rsp that chose a version", call("WithLine", "/langversion:10\n", true), null);
        same("preview on one line with other options", call("Upgraded", "-nowarn:1 -langversion:Preview"), "-nowarn:1 -langversion:11");
        same("preview by the slash form", call("Upgraded", "/langversion:preview\n"), "/langversion:11\n");
        same("a version the project chose", call("Upgraded", "-langversion:10\n"), null);
        return problems;
    }

    // Unity's compile writes in the project, and one run beside it (Editor/PurrSideCompile.cs) the same files where it
    // says. The facts name the sampler: another for another action, the same for code that only moved.
    static List<string> AnalyzerFiles(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        var result = Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _);
        if (result == null || result.Failed)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        const string action = "Player/Sprint";
        var compilation = lowered;
        var script = compilation.SyntaxTrees.Single(t => Path.GetFileName(t.FilePath) == "Hopper.cs");
        Compilation with(string text) => compilation.ReplaceSyntaxTree(script, CSharpSyntaxTree.ParseText(text, (CSharpParseOptions)script.Options, script.FilePath));
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var root = Path.Combine(Path.GetTempPath(), "purr-cs-files-" + Guid.NewGuid().ToString("N"));
        // The files a compile leaves in `at`, by name
        Dictionary<string, string> written(Compilation of, string project, string at, string named = "")
        {
            Directory.CreateDirectory(project);
            var file = new Handed(Path.Combine(project, "Game.UnityAdditionalFile.txt"), project + named);
            _ = of.WithAnalyzers(ImmutableArray.Create(analyzer), new AnalyzerOptions(ImmutableArray.Create<AdditionalText>(file))).GetAnalyzerDiagnosticsAsync().Result;
            return Directory.Exists(at) ? Directory.GetFiles(at).ToDictionary(Path.GetFileName, File.ReadAllText) : new Dictionary<string, string>();
        }
        string sampler(string name, string text)
        {
            var project = Path.Combine(root, name);
            var facts = written(with(text), project, Path.Combine(project, "Library", "Purr", "csharp")).GetValueOrDefault("Game.identities.json", "");
            return facts.Split('\n').FirstOrDefault(l => l.Contains("\"sampler\"")) ?? "none";
        }
        try
        {
            var project = Path.Combine(root, "beside");
            var side = Path.Combine(root, "side");
            var unitys = Path.Combine(project, "Library", "Purr", "csharp");
            var beside = written(compilation, project, side, "\npurr-output:" + side + "\n");
            if (Directory.Exists(unitys))
                problems.Add("a compile beside Unity's wrote in the project");
            var own = written(compilation, project, unitys);
            if (own.Count != 4 || !own.OrderBy(f => f.Key).SequenceEqual(beside.OrderBy(f => f.Key)))
                problems.Add($"a compile beside Unity's wrote {string.Join(", ", beside.Keys)}, and Unity's {string.Join(", ", own.Keys)}, or other text");
            // One of Unity's while a match plays on those files (PurrLiveHold)
            var held = Path.Combine(project, "Library", "Purr", "live", "held");
            Directory.CreateDirectory(Path.GetDirectoryName(held));
            File.WriteAllText(held, "");
            if (!own.OrderBy(f => f.Key).SequenceEqual(written(with(script.GetText().ToString().Replace("Player/Sprint", "Player/Dash")), project, unitys).OrderBy(f => f.Key)))
                problems.Add("a compile of Unity's while the match's files are held wrote to them");

            var text = script.GetText().ToString();
            var before = sampler("before", text);
            if (before == "none")
                problems.Add("the facts of code that reads input actions name no sampler");
            if (sampler("moved", "\n\n" + text) != before)
                problems.Add("code that only moved has another sampler in its facts");
            if (sampler("renamed", text.Replace(action, "Player/Dash")) == before)
                problems.Add("code that reads another input action has the same sampler in its facts");
        }
        finally
        {
            try { Directory.Delete(root, true); } catch (IOException) { }
        }
        return problems;
    }

    // A simulated class deriving from one declared in another assembly: each assembly is lowered on its own, so the
    // base assembly doesn't see subclasses or overrides declared here. Refused with PCS0501 on the direct subclass,
    // and quiet on classes under it.
    static List<string> AnalyzerCrossAssemblyInherit(string dll)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var parse = new CSharpParseOptions(LanguageVersion.CSharp9);
        var refs = References().ToList();
        var baseTree = CSharpSyntaxTree.ParseText(@"using PurrNet.Cheetah;
public class Unit : SimulatedIdentity
{
    public int health;
    [Simulate]
    protected virtual void Tick() => health++;
}
", parse, "Unit.cs");
        var baseComp = CSharpCompilation.Create("BaseGame", new[] { baseTree }, refs,
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        using var pe = new MemoryStream();
        var emitted = baseComp.Emit(pe);
        if (!emitted.Success)
        {
            problems.Add($"base assembly failed to emit: {string.Join("; ", emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))}");
            return problems;
        }
        var subTree = CSharpSyntaxTree.ParseText(@"using PurrNet.Cheetah;
public class Harvester : Unit
{
    public int carried;
    protected override void Tick() => carried++;
}
public class Elite : Harvester
{
    public int rank;
}
", parse, "Harvester.cs");
        var subComp = CSharpCompilation.Create("SubGame", new[] { subTree },
            refs.Append(MetadataReference.CreateFromImage(pe.ToArray())),
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var options = new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty);
        var pcs = subComp.WithAnalyzers(ImmutableArray.Create(analyzer), options).GetAnalyzerDiagnosticsAsync().Result
            .Where(d => d.Id.StartsWith("PCS", StringComparison.Ordinal))
            .OrderBy(d => d.Location.GetLineSpan().StartLinePosition.Line)
            .ToList();
        if (pcs.Count != 1 || pcs[0].Id != "PCS0501")
            problems.Add($"cross-assembly inheritance expected one PCS0501, got: {string.Join("; ", pcs.Select(d => $"{d.Id} line {d.Location.GetLineSpan().StartLinePosition.Line + 1}: {d.GetMessage()}"))}");
        else if (!pcs[0].GetMessage().Contains("another assembly") || !pcs[0].GetMessage().Contains("BaseGame"))
            problems.Add($"cross-assembly inheritance PCS0501 message didn't name the other assembly: {pcs[0].GetMessage()}");
        return problems;
    }

    // A plain assembly (a HUD's) with none of the game's simulated code: what it uses of the game's that is [Dev] is
    // PCS0599 in it too, the call the generator wrote of a static command among it, and not in an `#if` a release leaves out
    static List<string> AnalyzerDevElsewhere(string dll)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var parse = new CSharpParseOptions(LanguageVersion.CSharp9, preprocessorSymbols: new[] { "UNITY_EDITOR" });
        var refs = References().ToList();
        var gun = CSharpSyntaxTree.ParseText(@"using PurrNet;
using PurrNet.Cheetah;
public class Gun : SimulatedIdentity
{
    public int ammo;
    [Command] public void Reload() => ammo = 5;
    [Dev, Command] public void GiveAmmo(int amount) => ammo += amount;
}
public struct Gold : ISingleton { public int coins; }
public static class Cheats
{
    [Dev, Command] public static void GiveGold(ref Gold gold, int amount, [Sender] PlayerID sender) => gold.coins += amount;
}
", parse, "Gun.cs");
        Compilation game = CSharpCompilation.Create("Game", new[] { gun }, refs, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        CSharpGeneratorDriver.Create(new[] { new Generator().AsSourceGenerator() }, parseOptions: parse).RunGeneratorsAndUpdateCompilation(game, out game, out _);
        using var pe = new MemoryStream();
        var emitted = game.Emit(pe);
        if (!emitted.Success)
        {
            problems.Add($"the game's assembly failed to emit: {string.Join("; ", emitted.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error))}");
            return problems;
        }
        var hud = CSharpSyntaxTree.ParseText(@"using PurrNet.Cheetah;
public class Hud : UnityEngine.MonoBehaviour
{
    public Gun gun;
    void OnGUI()
    {
        gun.Reload();
        gun.GiveAmmo(5);
        PurrCommands.GiveGold(5);
#if DEBUG
        gun.GiveAmmo(50);
#endif
    }
    [Dev] void Cheat() => gun.GiveAmmo(500);
    void LogTick() => UnityEngine.Debug.Log(Match.tick);
    string Name() => nameof(Match.tick);
}
", parse, "Hud.cs");
        if (GameCode.Has(CSharpCompilation.Create("Plain", new[] { hud }, refs), default))
            problems.Add("a plain script with a [Dev] method is taken for the simulation's");
        var compilation = CSharpCompilation.Create("Hud", new[] { hud }, refs.Append(MetadataReference.CreateFromImage(pe.ToArray())),
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        var errors = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
        if (errors.Count > 0)
            problems.Add($"the HUD doesn't compile: {string.Join("; ", errors)}");
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var said = string.Join(", ", compilation.WithAnalyzers(ImmutableArray.Create(analyzer), new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty)).GetAnalyzerDiagnosticsAsync().Result
            .OrderBy(d => d.Location.SourceSpan.Start).Select(d => $"{d.Id}:{d.Location.GetLineSpan().StartLinePosition.Line + 1}"));
        if (said != "PCS0599:8, PCS0599:9, PCS0588:15")
            problems.Add($"a plain HUD expected PCS0599 at lines 8 and 9 and PCS0588 at line 15, got: {said}");
        return problems;
    }

    // UnityEngine.Time in simulated code is PCS0588 naming Match.<member>; plain [View] and plain MonoBehaviour keep Unity's Time.
    static List<string> AnalyzerUnityTime(string dll)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var parse = new CSharpParseOptions(LanguageVersion.Preview);
        var refs = References().ToList();
        var tree = CSharpSyntaxTree.ParseText(@"using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
public class Timed : SimulatedIdentity
{
    public float age;
    [Local] public float shown;
    [Simulate] void Step() { age += Time.deltaTime; }
    [Command] public void Pause([Sender] PlayerID sender = default) { Time.timeScale = 0; }
    [View] void Show() { shown += Time.deltaTime; }
}
public class PlainTimed : MonoBehaviour
{
    public float shown;
    void Update() { shown += Time.deltaTime; }
}
", parse, "Timed.cs");
        var comp = CSharpCompilation.Create("TimedGame", new[] { tree }, refs,
            new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(Assembly.LoadFrom(Path.GetFullPath(dll)).GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var options = new AnalyzerOptions(ImmutableArray<AdditionalText>.Empty);
        var pcs = comp.WithAnalyzers(ImmutableArray.Create(analyzer), options).GetAnalyzerDiagnosticsAsync().Result
            .Where(d => d.Id.StartsWith("PCS", StringComparison.Ordinal))
            .OrderBy(d => d.Location.GetLineSpan().StartLinePosition.Line)
            .ToList();
        if (pcs.Count != 2 || pcs[0].Id != "PCS0588" || pcs[1].Id != "PCS0588")
            problems.Add($"UnityEngine.Time in simulated code expected two PCS0588, got: {string.Join("; ", pcs.Select(d => $"{d.Id} line {d.Location.GetLineSpan().StartLinePosition.Line + 1}: {d.GetMessage()}"))}");
        else if (!pcs[0].GetMessage().Contains("Match.deltaTime") || !pcs[1].GetMessage().Contains("Match.timeScale"))
            problems.Add($"PCS0588 messages didn't name Match.<member>: {string.Join("; ", pcs.Select(d => d.GetMessage()))}");
        foreach (var d in pcs)
        {
            if (d.GetMessage().Length > 110 || !d.GetMessage().Contains("write `Match."))
                problems.Add($"Expected a short PCS0588 that says the clock fix. Got {d.GetMessage()}");
        }
        return problems;
    }
}
