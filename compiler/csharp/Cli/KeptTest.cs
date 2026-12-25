// What Unity's compiles keep on the machine (KeptLowerings.cs, in the package's Editor/CodeGen): each assembly names its
// own lowering in its code, by a key of what it was compiled from, and that lowering is kept by it.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Reflection;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.Diagnostics;
using PurrNet.Cheetah.CSharp;
using PurrNet.Cheetah.Kept;

static partial class Program
{
    // `run` handed a folder of its own to keep lowerings in, which is not this machine's
    static List<string> Keeping(Func<string, List<string>> run)
    {
        const string named = "PURR_LOWERED";
        var before = Environment.GetEnvironmentVariable(named);
        var kept = Path.Combine(Path.GetTempPath(), "purr-cs-kept-" + Guid.NewGuid().ToString("N"));
        Environment.SetEnvironmentVariable(named, kept);
        try
        {
            return run(kept);
        }
        finally
        {
            Environment.SetEnvironmentVariable(named, before);
            try { Directory.Delete(kept, true); } catch (IOException) { }
        }
    }

    static List<string> AnalyzerKept(string dll, string folder, string kept)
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
        var root = Path.Combine(Path.GetTempPath(), "purr-cs-projects-" + Guid.NewGuid().ToString("N"));
        string lowers(string project) => Path.Combine(root, project, "Library", "Purr", "csharp");
        SortedDictionary<string, string> files(string at) => new SortedDictionary<string, string>(!Directory.Exists(at) ? new Dictionary<string, string>()
            : Directory.GetFiles(at).ToDictionary(Path.GetFileName, File.ReadAllText), StringComparer.Ordinal);
        bool same(SortedDictionary<string, string> a, SortedDictionary<string, string> b) => a.SequenceEqual(b);
        // The game's files in `project`, with `text` for its runner's where there is one, compiled as Unity compiles them.
        // The key its assembly names, read from its DLL as the editor reads it
        string compile(string project, Func<string, string> text = null, Compilation of = null, string named = "")
        {
            of ??= game;
            var assets = Path.Combine(root, project, "Assets");
            Directory.CreateDirectory(assets);
            of = of.RemoveAllSyntaxTrees().AddSyntaxTrees(of.SyntaxTrees.Select(tree => CSharpSyntaxTree.ParseText(
                text != null && Path.GetFileName(tree.FilePath) == "Runner.cs" ? text(tree.ToString()) : tree.ToString(), (CSharpParseOptions)tree.Options,
                Path.Combine(assets, Path.GetFileName(tree.FilePath)), System.Text.Encoding.UTF8)));
            var additional = ImmutableArray.Create<AdditionalText>(new Handed(Path.Combine(root, project, "Game.UnityAdditionalFile.txt"), Path.Combine(root, project) + named));
            CSharpGeneratorDriver.Create(new[] { generator }, additional, (CSharpParseOptions)of.SyntaxTrees.First().Options).RunGeneratorsAndUpdateCompilation(of, out var compiled, out _);
            _ = compiled.WithAnalyzers(ImmutableArray.Create(analyzer), new AnalyzerOptions(additional)).GetAnalyzerDiagnosticsAsync().Result;
            var made = Path.Combine(root, "Game.dll");
            using (var file = File.Create(made))
            {
                var emitted = compiled.Emit(file);
                if (!emitted.Success)
                    problems.Add("the game with the generator's files doesn't compile: " + emitted.Diagnostics.First(d => d.Severity == DiagnosticSeverity.Error));
            }
            return AssemblyKey.Of(made);
        }
        // Whether what is kept by `key` is `lowering` but for its own key
        void holds(string what, string key, SortedDictionary<string, string> lowering)
        {
            var own = new SortedDictionary<string, string>(lowering, StringComparer.Ordinal);
            if (!own.Remove("Game.key", out var says) || says != key)
                problems.Add($"{what}: its files say they are of `{says ?? "none"}`, and its assembly of `{key ?? "none"}`");
            if (key == null || own.Count == 0 || !same(own, files(Path.Combine(kept, "Game", key))))
                problems.Add($"{what}: what is kept by `{key ?? "none"}` isn't what the compile wrote ({string.Join(", ", own.Keys)})");
        }
        try
        {
            var key = compile("one");
            var first = files(lowers("one"));
            holds("a compile of Unity's", key, first);
            if (!first.ContainsKey("Game.purr") || !first.ContainsKey("Game.identities.json"))
                problems.Add("a compile of Unity's left " + string.Join(", ", first.Keys));

            const string line = "[Simulate]";
            string edited(string text) => text.Substring(0, text.IndexOf(line, StringComparison.Ordinal)) + "[Simulate] void Edited() { edits++; } public int edits; " + text.Substring(text.IndexOf(line, StringComparison.Ordinal));
            var changed = compile("one", edited);
            var second = files(lowers("one"));
            holds("a line changed", changed, second);
            if (changed == key || same(first, second))
                problems.Add("a line changed is of the same key, or lowers to the same");
            if (compile("one") != key || !same(first, files(lowers("one"))))
                problems.Add("the line put back is of another key than before, or lowers to other files");
            // A comment moves the lines the map has, and changes nothing else: another lowering all the same
            if (compile("one", text => "// a line more\n" + text) == key)
                problems.Add("a file with a line more is of the same key");

            // Another project of the same files, its folder another
            if (compile("two") != key || !same(first, files(lowers("two"))))
                problems.Add("the same files in another project are of another key, or lower to other files");

            // ...or given to the compiler in another order (a compile beside Unity's own)
            if (compile("one", null, game.RemoveAllSyntaxTrees().AddSyntaxTrees(game.SyntaxTrees.Reverse()).WithReferences(game.References.Reverse())) != key || !same(first, files(lowers("one"))))
                problems.Add("the same files in another order are of another key, or lower to other files");

            // Compiled against another of what it refers to, or with another symbol
            var api = game.References.First();
            var other = CSharpCompilation.Create("Other", new[] { CSharpSyntaxTree.ParseText("public class Other { public const int It = 1; }", parse) }, game.References, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
            var otherAgain = other.ReplaceSyntaxTree(other.SyntaxTrees[0], CSharpSyntaxTree.ParseText("public class Other { public const int It = 2; }", parse));
            MetadataReference made(Compilation of)
            {
                using var bytes = new MemoryStream();
                of.WithOptions(((CSharpCompilationOptions)of.Options).WithDeterministic(true)).Emit(bytes);
                return MetadataReference.CreateFromImage(bytes.ToArray());
            }
            var against = compile("one", null, game.AddReferences(made(other)));
            if (against == key || against != compile("one", null, game.AddReferences(made(other))) || against == compile("one", null, game.AddReferences(made(otherAgain))))
                problems.Add("the key doesn't follow what the assembly refers to");
            var symbols = parse.WithPreprocessorSymbols(parse.PreprocessorSymbolNames.Append("ANOTHER"));
            if (compile("one", null, game.RemoveAllSyntaxTrees().AddSyntaxTrees(game.SyntaxTrees.Select(t => CSharpSyntaxTree.ParseText(t.ToString(), symbols, t.FilePath, System.Text.Encoding.UTF8)))) == key)
                problems.Add("the key doesn't follow the symbols an assembly is compiled with");

            // An assembly with nothing simulated keeps that it has none
            holds("a plain assembly", compile("plain", null, game.RemoveAllSyntaxTrees().AddSyntaxTrees(CSharpSyntaxTree.ParseText("public class Plain { }", parse, "Plain.cs"))), files(lowers("plain")));

            // One of Unity's while a match plays on the project's files (PurrLiveHold) is kept, and writes nothing there
            compile("one");
            var held = Path.Combine(root, "one", "Library", "Purr", "live", "held");
            Directory.CreateDirectory(Path.GetDirectoryName(held));
            File.WriteAllText(held, "");
            var aside = compile("one", text => edited(text).Replace("edits++", "edits += 2"));
            if (!same(first, files(lowers("one"))))
                problems.Add("a compile of Unity's while the match's files are held wrote to them");
            if (!files(Path.Combine(kept, "Game", aside)).TryGetValue("Game.purr", out var purr) || !purr.Contains("edits += 2"))
                problems.Add("a compile of Unity's while the match's files are held isn't kept");
            // ...but one run beside it writes where it says (PurrSideCompile)
            var side = Path.Combine(root, "side");
            holds("a compile beside Unity's", compile("one", edited, null, "\npurr-output:" + side + "\n"), files(side));
            File.Delete(held);

            // Files another program reads as they are written say no key, so they are written again
            var at = Path.Combine(lowers("one"), "Game");
            using (new FileStream(at + ".purr", FileMode.Open, FileAccess.Read, FileShare.Read))
                if (OperatingSystem.IsWindows() && (KeptLowerings.Get("Game", changed).Write(at, changed) || Lowering.KeyOf(at) != null))
                    problems.Add("files that couldn't all be written say which lowering they are of");
            if (!KeptLowerings.Get("Game", changed).Write(at, changed) || !same(second, files(lowers("one"))))
                problems.Add("a kept lowering put in the project isn't what the compile wrote there");

            // No more of an assembly's than some, the longest unused first
            for (var i = 0; i < 40; i++)
            {
                var one = i.ToString("x32");
                KeptLowerings.Keep("Many", one, new Lowering(null, null, null, null, new byte[0]));
                Directory.SetLastWriteTimeUtc(KeptLowerings.Of("Many", one), DateTime.UtcNow.AddMinutes(i - 100));
                if (i == 20) KeptLowerings.Get("Many", 0.ToString("x32"));
            }
            KeptLowerings.Keep("Many", 40.ToString("x32"), new Lowering(null, null, null, null, new byte[0]));
            var many = Directory.GetDirectories(Path.Combine(kept, "Many")).Select(Path.GetFileName).ToHashSet();
            if (many.Count != 32 || !many.Contains(0.ToString("x32")) || many.Contains(1.ToString("x32")))
                problems.Add($"{many.Count} lowerings of an assembly are kept, or not those used last");

            foreach (var none in new[] { typeof(object).Assembly.Location, Path.GetFullPath(sources[0]), Path.Combine(root, "no such file") })
                if (AssemblyKey.Of(none) is string found)
                    problems.Add($"`{none}` names a lowering, `{found}`");
        }
        finally
        {
            try { Directory.Delete(root, true); } catch (IOException) { }
        }
        return problems;
    }
}
