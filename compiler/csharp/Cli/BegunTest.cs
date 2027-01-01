// Each C# test lowered as Unity's compile lowers it, against the lowering of the whole compile. In Unity the generator
// begins the lowering beside the compiler's own work and the analyzer takes the end of it (Lowering/BegunLowering.cs);
// anywhere else each reads the compile from the start. The two must write the same of the same code: the generator's
// files, the Purr, its facts and hints, the C# each line came from, and what is said.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Diagnostics;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    static bool testing;
    static int begunCompared;

    // `game` is the compile before the generator, `whole` after it. What differs, or null
    static string BegunLikeWhole(Compilation game, Compilation whole, CSharpParseOptions parse, string root)
    {
        var simulated = GameCode.SimulatedTrees(whole, default);
        if (simulated == null || !Directory.Exists(root))
            return null;
        if (whole.SyntaxTrees.Select(OtherNodes).FirstOrDefault(found => found != null) is string wrong)
            return wrong;
        var file = new Handed(whole.AssemblyName + ".UnityAdditionalFile.txt", root);
        // (as in the compiler, where it begins before the generator's turn)
        UnityCompile.InCompiler = true;
        CSharpGeneratorDriver.Create(new[] { new Generator().AsSourceGenerator() }, ImmutableArray.Create<AdditionalText>(file), parse)
            .RunGeneratorsAndUpdateCompilation(game, out var compiled, out _);
        UnityCompile.InCompiler = false;
        string text(SyntaxTree tree) => tree == null ? "nothing" : tree.FilePath + "\n" + tree;
        // (but for the file that names the lowering, which only Unity's compile has: KeptTest.cs)
        var (mine, theirs) = (compiled.SyntaxTrees.Where(t => Generator.Wrote(t) && !t.FilePath.EndsWith(UnityCompile.KeyFile)).OrderBy(t => t.FilePath, StringComparer.Ordinal).ToList(),
            whole.SyntaxTrees.Where(Generator.Wrote).OrderBy(t => t.FilePath, StringComparer.Ordinal).ToList());
        for (int i = 0; i < Math.Max(mine.Count, theirs.Count); i++)
            if (Differs("the generator's files", text(theirs.ElementAtOrDefault(i)), text(mine.ElementAtOrDefault(i))) is string other)
                return other;
        var begun = BegunLowering.Of(compiled, GameCode.SimulatedTrees(compiled, default));
        if (begun == null)
            return "the generator began no lowering in Unity's compile";
        var result = begun.Result(default);
        if (result == null)
            return "the lowering begun in Unity's compile says the C# has errors";
        var from = Path.GetFullPath(root).Replace('\\', '/').TrimEnd('/') + "/";
        var expected = Lowerer.Lower(whole, from, true, null, simulated.Select(tree => tree.FilePath ?? "").ToHashSet(StringComparer.Ordinal));
        begunCompared++;
        string said(LoweringResult of) => string.Join("\n", of.Diagnostics);
        string sources(LoweringResult of) => string.Join("\n", of.Sources.OrderBy(s => s.Key).Select(s => s.Key + " " + s.Value?.GetLineSpan()));
        return Differs("what is said", said(expected), said(result)) ?? Differs("the Purr", expected.Purr, result.Purr)
            ?? Differs("the facts", expected.Identities() ?? "", result.Identities() ?? "") ?? Differs("the hints", expected.ThreadHints(), result.ThreadHints())
            ?? Differs("the lines' C#", sources(expected), sources(result));
    }

    static readonly Dictionary<int, Type> kindClass = new Dictionary<int, Type>();

    // The lists of a file's nodes (Lowering/SyntaxNodes.cs) against the walks they stand for, and what they take for
    // granted: that the nodes of one kind are of one class, in every test. What differs, or null
    static string OtherNodes(SyntaxTree tree)
    {
        var nodes = tree.GetRoot().DescendantNodes().ToList();
        foreach (var node in nodes)
        {
            if (!kindClass.TryGetValue(node.RawKind, out var of))
                kindClass[node.RawKind] = of = node.GetType();
            if (of != node.GetType())
                return $"{node.Kind()} is both {of.Name} and {node.GetType().Name}, so a list by kind has nodes that aren't of its class";
        }
        bool same<T>() where T : SyntaxNode => tree.All<T>().SequenceEqual(nodes.OfType<T>())
            && nodes.OfType<MemberDeclarationSyntax>().All(member => member.Under<T>().SequenceEqual(member.DescendantNodes().OfType<T>()));
        return tree.All().SequenceEqual(nodes) && same<ExpressionSyntax>() && same<SimpleNameSyntax>() && same<StatementSyntax>()
            && tree.AllOf<ArgumentSyntax, AssignmentExpressionSyntax, LocalFunctionStatementSyntax>().SequenceEqual(nodes.Where(n => n is ArgumentSyntax || n is AssignmentExpressionSyntax || n is LocalFunctionStatementSyntax))
            && tree.Declared<MemberDeclarationSyntax>().SequenceEqual(tree.GetRoot().DescendantNodes(SyntaxNodes.InTypes).OfType<MemberDeclarationSyntax>())
            ? null : $"the lists of {Path.GetFileName(tree.FilePath)}'s nodes aren't what a walk of it finds";
    }

    // Which of a test's files the read passes write again, against its read-again.expected: each written again is another
    // compilation to bind (Lowering/Lowerer.ReadAs.MayRun.cs), so what the simulation never runs is left as it is
    static bool ReadAgain(string dir)
    {
        const string changed = ", which changed ";
        var files = new SortedSet<string>(StringComparer.Ordinal);
        Lowerer.Did = step => files.UnionWith(step.Contains(changed) ? step.Substring(step.IndexOf(changed, StringComparison.Ordinal) + changed.Length).Split(", ") : new string[0]);
        try
        {
            Lowerer.Lower(lowered);
        }
        finally
        {
            Lowerer.Did = null;
        }
        var expected = File.ReadAllLines(Path.Combine(dir, "read-again.expected")).Where(line => line.Length > 0).ToList();
        if (expected.SequenceEqual(files))
            return true;
        Console.Error.WriteLine($"purr-cs: the read passes write {string.Join(", ", files)} again, and read-again.expected has {string.Join(", ", expected)}");
        return false;
    }

    // Unity's compiles with the package's own DLL, generator and analyzer: what each leaves in the project and says is
    // what the analyzer does alone, which reads the compile from the start. Of a compile whose C# is whole, one with
    // errors, one another generator has written in since the lowering began, and one with nothing simulated
    static List<string> AnalyzerBegun(string dll, string folder)
    {
        var problems = new List<string>();
        if (!File.Exists(dll))
            return problems;
        var sources = Directory.GetFiles(folder, "*.cs", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).ToList();
        if (Lower(sources, new List<string>(), null, "Game", Path.GetFullPath(folder), out _, out _) == null)
        {
            problems.Add($"`{folder}` doesn't compile for the simulation");
            return problems;
        }
        var game = lowered.RemoveSyntaxTrees(lowered.SyntaxTrees.Where(Generator.Wrote));
        var parse = (CSharpParseOptions)game.SyntaxTrees.First().Options;
        var shipped = Assembly.LoadFrom(Path.GetFullPath(dll));
        var analyzer = (DiagnosticAnalyzer)Activator.CreateInstance(shipped.GetType("PurrNet.Cheetah.CSharp.PurrAnalyzer"));
        var generator = ((IIncrementalGenerator)Activator.CreateInstance(shipped.GetType("PurrNet.Cheetah.CSharp.Generator"))).AsSourceGenerator();
        var table = shipped.GetType("PurrNet.Cheetah.CSharp.BegunLowering").GetField("begun", BindingFlags.Static | BindingFlags.NonPublic).GetValue(null);
        void inCompiler(bool so) => shipped.GetType("PurrNet.Cheetah.CSharp.UnityCompile").GetField("InCompiler", BindingFlags.Static | BindingFlags.NonPublic).SetValue(null, so);
        bool begins(Compilation of) => (bool)table.GetType().GetMethod("TryGetValue").Invoke(table, new object[] { of.SyntaxTrees.First(), null });
        var root = Path.Combine(Path.GetTempPath(), "purr-cs-begun-" + Guid.NewGuid().ToString("N"));
        SyntaxTree file(string name, string text) => CSharpSyntaxTree.ParseText(text, parse, Path.Combine(Path.GetFullPath(folder), name), System.Text.Encoding.UTF8);
        // What a compile leaves in the project and says. `later` is what another generator writes, which this one's
        // compile hasn't, `begun` whether the generator begins the lowering, as in Unity's compile, and `early` whether
        // before its turn, as in the compiler
        (string Left, string Said) compile(Compilation of, string project, bool begun, bool early, params SyntaxTree[] later)
        {
            inCompiler(early);
            Directory.CreateDirectory(project);
            var files = ImmutableArray.Create<AdditionalText>(new Handed(Path.Combine(project, "Game.UnityAdditionalFile.txt"), project));
            CSharpGeneratorDriver.Create(new[] { generator }, files, (CSharpParseOptions)of.SyntaxTrees.First().Options).RunGeneratorsAndUpdateCompilation(of, out var compiled, out _);
            if (!begun)
                shipped.GetType("PurrNet.Cheetah.CSharp.BegunLowering").GetMethod("Of", BindingFlags.Static | BindingFlags.NonPublic).Invoke(null, new object[] { compiled, new HashSet<SyntaxTree>() });
            compiled = compiled.AddSyntaxTrees(later);
            var said = compiled.WithAnalyzers(ImmutableArray.Create(analyzer), new AnalyzerOptions(files)).GetAnalyzerDiagnosticsAsync().Result
                .Select(d => d.ToString()).OrderBy(d => d, StringComparer.Ordinal);
            if (begins(compiled))
                problems.Add("a lowering the generator began is still kept after the analyzer");
            var at = Path.Combine(project, "Library", "Purr", "csharp");
            var left = !Directory.Exists(at) ? "nothing" : string.Join("\n", Directory.GetFiles(at).OrderBy(f => f, StringComparer.Ordinal).Select(f => Path.GetFileName(f) + ":\n" + File.ReadAllText(f)));
            return (left, string.Join("\n", said));
        }
        // `leaves` is in what is left, or not to be there with a `!`
        void same(string what, Compilation of, string leaves, params SyntaxTree[] later)
        {
            var project = Path.Combine(root, "project");
            var alone = compile(of, project, false, false, later);
            Directory.Delete(project, true);
            foreach (bool early in new[] { false, true })
            {
                string when = early ? what + ", begun early" : what;
                var begun = compile(of, project, true, early, later);
                if (Differs("what is said", alone.Said, begun.Said) is string said)
                    problems.Add($"{when}: {said}");
                if (Differs("what is left", alone.Left, begun.Left) is string left)
                    problems.Add($"{when}: {left}");
                if (begun.Left.Contains(leaves.TrimStart('!')) == leaves.StartsWith("!"))
                    problems.Add($"{when}: {leaves} isn't so of what is left:\n{begun.Left}");
                if (begun.Said.Contains("PCS0999"))
                    problems.Add($"{when}: {begun.Said}");
                Directory.Delete(project, true);
            }
        }
        try
        {
            var runner = game.SyntaxTrees.Single(t => Path.GetFileName(t.FilePath) == "Runner.cs");
            Compilation with(SyntaxTree tree, string text) => game.ReplaceSyntaxTree(tree, CSharpSyntaxTree.ParseText(text, parse, tree.FilePath, System.Text.Encoding.UTF8));
            CSharpGeneratorDriver.Create(new[] { generator }, parseOptions: parse).RunGeneratorsAndUpdateCompilation(game, out var compiled, out _);
            if (begins(compiled))
                problems.Add("the generator begins a lowering in an IDE's compile");
            inCompiler(true);
            CSharpGeneratorDriver.Create(new[] { generator }, parseOptions: parse).RunGeneratorsAndUpdateCompilation(game, out compiled, out _);
            if (begins(compiled))
                problems.Add("the lowering begun early in a compile that isn't Unity's is kept");
            CSharpGeneratorDriver.Create(new[] { generator }, ImmutableArray.Create<AdditionalText>(new Handed(Path.Combine(root, "Game.UnityAdditionalFile.txt"), Path.GetTempPath())), parse)
                .RunGeneratorsAndUpdateCompilation(game, out compiled, out _);
            if (!begins(compiled))
                problems.Add("the generator begins no lowering in Unity's compile");

            same("a compile of Unity's", game, "Game.purr:");
            // The first file is of another project's folder, which the lowering begun early takes for this one's: from there
            // the two classes come in the other order
            SyntaxTree of(string project, string name) => CSharpSyntaxTree.ParseText("using PurrNet.Cheetah; public class " + name + " : SimulatedIdentity { public int turns; [Simulate] void Turn() { turns++; } }",
                parse, Path.Combine(root, project, "Assets", name + ".cs"), System.Text.Encoding.UTF8);
            var apart = game.RemoveAllSyntaxTrees().AddSyntaxTrees(of("beside", "Second"), of("project", "First"));
            if (Lowerer.InOrder(apart.SyntaxTrees, Path.Combine(root, "beside")).SequenceEqual(Lowerer.InOrder(apart.SyntaxTrees, Path.Combine(root, "project"))))
                problems.Add("the files of two folders have one order from both, so this doesn't test what it is for");
            same("a compile with files of two projects", apart, "Game.purr:");
            same("C# with an error in a simulated class", with(runner, runner.ToString().Replace("[Simulate]", "[Simulate] int nothing = missing; ")), "!Game.purr:");
            var helpers = game.SyntaxTrees.Single(t => Path.GetFileName(t.FilePath) == "Helpers.cs");
            same("C# with an error in what a simulated class calls", with(helpers, helpers.ToString().Replace("return weights", "return missing + weights")), "!Game.purr:");
            // What another generator writes since: simulated code of its own, plain code, and what the game's code lacks without it
            same("a simulated class another generator writes", game, "Written", file("Written.g.cs", "using PurrNet.Cheetah; public class Written : SimulatedIdentity { public int turns; [Simulate] void Turn() { turns++; } }"));
            same("a plain class another generator writes", game, "!Written", file("Written.g.cs", "public class Written { public int turns; }"));
            same("a simulated class that needs what another generator writes", game.AddSyntaxTrees(file("Needs.cs", "using PurrNet.Cheetah; public class Needs : SimulatedIdentity { public int turns; [Simulate] void Turn() { turns += Written.Turns; } }")),
                "Needs", file("Written.g.cs", "public static class Written { public const int Turns = 3; }"));
            same("a plain assembly", game.RemoveAllSyntaxTrees().AddSyntaxTrees(file("Plain.cs", "public class Plain { public int turns; }")), "Game.none:");
            // A player's compile writes nothing: the game's Purr is the editor's (UnityCompile.OutputPath)
            var player = parse.WithPreprocessorSymbols(parse.PreprocessorSymbolNames.Where(s => s != "UNITY_EDITOR").Append("UNITY_STANDALONE"));
            same("a player's compile", game.RemoveAllSyntaxTrees().AddSyntaxTrees(game.SyntaxTrees.Select(t => CSharpSyntaxTree.ParseText(t.ToString(), player, t.FilePath, System.Text.Encoding.UTF8))), "nothing");
        }
        finally
        {
            inCompiler(false);
            try { Directory.Delete(root, true); } catch (IOException) { }
        }
        return problems;
    }

    static string Differs(string what, string whole, string begun, string by = "the lowering begun in Unity's compile")
    {
        if (whole == begun)
            return null;
        var (a, b) = (whole.Split('\n'), begun.Split('\n'));
        int at = 0;
        while (at < a.Length && at < b.Length && a[at] == b[at])
            at++;
        return $"{what} of {by} differ at line {at + 1}: `{b.ElementAtOrDefault(at)}` for `{a.ElementAtOrDefault(at)}`";
    }
}
