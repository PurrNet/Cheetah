// purr-cs --port <folder> [--purrc <purrc>] [--update] [<case>...]: the porter (compiler/csharp/Porter) over each case
// of the folder, a folder of scripts as a developer would give them. Each script must come out, byte for byte, as its
// `<name>.ported.cs` beside it (a script with no such file must come out exactly as it went in), and what the porter
// says (`purr port`'s words, without the diff) as the case's `said.expected`. `chosen.txt` names the scripts chosen, a
// path a line (the others are compiled beside them, as the assembly's other code, and never changed); with none, every
// script is chosen as a folder's are. `named.txt` names those named by themselves, which are ported even where they
// look like presentation. A case whose port leaves nothing lowers with no refusal and purrc takes what it lowers to,
// with the packages its `purr.txt` names (a package's file a line, from the case's folder); `<case>.purr.expected`
// pins that Purr (the port's run test builds it: compiler/tests/CMakeLists.txt). With --update the expected files are
// written instead: read what changed in them before keeping it.
//
// Beside the cases, `messages`: each of Unity's messages the lowering runs (Lowerer.MarkFor) is marked by the porter
// as the lowering takes it, so a message the lowering learns to run is ported with no change to the porter, and one it
// can't mark fails here.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;
using PurrNet.Cheetah.CSharp.Porting;

static partial class Program
{
    static int PortTests(string folder, string purrc, bool update, List<string> only, TextWriter say)
    {
        int failed = 0, run = 0;
        var references = References().ToList();
        if (only.Count == 0 || only.Contains("messages"))
        {
            run++;
            var problems = PortMessages(references);
            var taken = Lowerer.MessageNames.Where(m => Lowerer.MarkFor(m) != null).OrderBy(m => m, StringComparer.Ordinal);
            say.WriteLine((problems.Count == 0 ? "ok     " : "FAILED ") + "messages (" + string.Join(", ", taken) + ")");
            foreach (var problem in problems)
                say.WriteLine("  " + problem.Replace("\n", "\n  "));
            if (problems.Count > 0)
                failed++;
        }
        foreach (var dir in Directory.GetDirectories(folder).OrderBy(d => d, StringComparer.Ordinal))
        {
            string name = Path.GetFileName(dir);
            if (only.Count > 0 && !only.Contains(name))
                continue;
            run++;
            var problems = PortCase(dir, references, purrc, update);
            say.WriteLine((problems.Count == 0 ? "ok     " : "FAILED ") + name);
            foreach (var problem in problems)
                say.WriteLine("  " + problem.Replace("\n", "\n  "));
            if (problems.Count > 0)
                failed++;
        }
        say.WriteLine($"{run - failed} of {run} passed");
        return failed == 0 ? 0 : 1;
    }

    static List<string> PortCase(string dir, List<MetadataReference> references, string purrc, bool update)
    {
        var problems = new List<string>();
        string Rel(string path) => Path.GetRelativePath(dir, path).Replace('\\', '/');
        var scripts = Directory.GetFiles(dir, "*.cs", SearchOption.AllDirectories).Where(p => !p.EndsWith(".ported.cs", StringComparison.Ordinal))
            .OrderBy(Rel, StringComparer.Ordinal).ToList();
        var chosen = PortList(dir, "chosen.txt");
        var named = PortList(dir, "named.txt");
        // The packages the case names (purr.txt), whose C# the scripts are compiled with, as a test folder's are
        var packages = Path.Combine(dir, "purr.txt");
        var purr = File.Exists(packages) ? File.ReadAllLines(packages).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(dir, l)).ToList() : null;
        if (purr != null)
        {
            references = references.ToList();
            if (purrc == null || !PurrDeclared(purr, purrc, new CSharpParseOptions(LanguageVersion.Preview), references))
            {
                problems.Add(purrc == null ? "its purr.txt needs --purrc, which writes what the Purr files declare as C#" : "purrc couldn't write the C# of the packages its purr.txt names (what it said is above)");
                return problems;
            }
        }
        var request = new PortRequest { Root = dir, References = references };
        foreach (var path in scripts)
            request.Sources.Add(new PortSource(path, File.ReadAllBytes(path), chosen == null || chosen.Contains(Rel(path)), named != null && named.Contains(Rel(path))));
        var result = Porter.Port(request);

        // Each script as it comes out
        var after = new Dictionary<string, byte[]>(StringComparer.Ordinal);
        foreach (var path in scripts)
        {
            var before = File.ReadAllBytes(path);
            var ported = result.Files.FirstOrDefault(f => f.Path == path)?.After ?? before;
            after[path] = ported;
            var portedPath = path.Substring(0, path.Length - 3) + ".ported.cs";
            var expected = File.Exists(portedPath) ? File.ReadAllBytes(portedPath) : before;
            if (update)
            {
                if (ported.SequenceEqual(before))
                {
                    if (File.Exists(portedPath))
                        File.Delete(portedPath);
                }
                else if (!ported.SequenceEqual(expected))
                    File.WriteAllBytes(portedPath, ported);
            }
            else if (!ported.SequenceEqual(expected))
                problems.Add($"{Rel(path)} comes out other than {(File.Exists(portedPath) ? Rel(portedPath) : "it went in")}: {FirstDifference(expected, ported)}");
        }

        // What the porter says
        string said = Porter.Say(result, Rel, diff: false);
        var saidPath = Path.Combine(dir, "said.expected");
        if (update)
            File.WriteAllText(saidPath, said);
        else
        {
            string pinned = File.Exists(saidPath) ? File.ReadAllText(saidPath).Replace("\r\n", "\n") : "";
            if (pinned != said)
                problems.Add("the porter says other than said.expected: " + FirstDifference(Encoding.UTF8.GetBytes(pinned), Encoding.UTF8.GetBytes(said)));
        }

        // The port lowered, and compiled by purrc
        var purrPath = Path.Combine(dir, Path.GetFileName(dir) + ".purr.expected");
        if (result.AnythingLeft)
        {
            if (File.Exists(purrPath))
                problems.Add($"{Rel(purrPath)} pins the Purr of a port that leaves refusals: the port lowers to nothing");
            return problems;
        }
        var parse = new CSharpParseOptions(LanguageVersion.Preview);
        // An editor script (in an `Editor` folder) is compiled apart from the game's, as Unity compiles it
        var trees = scripts.Where(p => !Rel(p).Split('/').Reverse().Skip(1).Contains("Editor"))
            .Select(p => CSharpSyntaxTree.ParseText(PortDecode(after[p]), parse, p)).ToList();
        var options = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, nullableContextOptions: NullableContextOptions.Disable);
        Compilation compilation = CSharpCompilation.Create("Assembly-CSharp", trees, references, options);
        // A program starts in a scene, which a Unity project's bake writes with the objects on it: a case with no
        // scene of its own is given one with an object of each simulated class it has
        if (!trees.Any(t => t.ToString().Contains("IScene")))
        {
            var spawns = compilation.GetSymbolsWithName(_ => true, SymbolFilter.Type).OfType<INamedTypeSymbol>()
                .Where(t => t.TypeKind == TypeKind.Class && !t.IsAbstract && !t.IsGenericType && PortSimulated(t))
                .Select(t => $"        PurrNet.Cheetah.Match.Spawn(new {t.ToDisplayString()}());\n").OrderBy(s => s, StringComparer.Ordinal);
            string scene = "public struct Main : PurrNet.Cheetah.IScene { }\n\npublic static class PortScene\n{\n"
                + "    [PurrNet.Cheetah.On<PurrNet.Cheetah.Events.EarlySpawned>, PurrNet.Cheetah.With<Main>]\n    static void Setup()\n    {\n"
                + string.Concat(spawns) + "    }\n}\n";
            trees.Add(CSharpSyntaxTree.ParseText(scene, parse, Path.Combine(dir, "Scene.g.cs")));
            compilation = CSharpCompilation.Create("Assembly-CSharp", trees, references, options);
        }
        CSharpGeneratorDriver.Create(new Generator().AsSourceGenerator()).WithUpdatedParseOptions(parse)
            .RunGeneratorsAndUpdateCompilation(compilation, out compilation, out _);
        var errors = compilation.GetDiagnostics().Where(d => d.Severity == DiagnosticSeverity.Error).ToList();
        if (errors.Count > 0)
        {
            problems.AddRange(errors.Select(e => "the port doesn't compile as C#: " + e));
            return problems;
        }
        var lowering = Lowerer.Lower(compilation, dir, false, null);
        var refused = lowering.Diagnostics.Where(d => !d.IsHint).ToList();
        if (refused.Count > 0 || lowering.Failed)
        {
            problems.AddRange(refused.Select(d => "the port says nothing is left, and the lowering refuses: " + d));
            return problems;
        }
        if (update && File.Exists(purrPath))
            File.WriteAllText(purrPath, lowering.Purr);
        else if (File.Exists(purrPath) && File.ReadAllText(purrPath).Replace("\r\n", "\n") != lowering.Purr)
            problems.Add($"the port lowers to other Purr than {Rel(purrPath)}: " + FirstDifference(Encoding.UTF8.GetBytes(File.ReadAllText(purrPath).Replace("\r\n", "\n")), Encoding.UTF8.GetBytes(lowering.Purr)));
        if (purrc != null && !Compile(purrc, lowering, null, purr == null ? null : PurrArguments(purr)))
            problems.Add("purrc doesn't take the Purr the port lowers to (what it said is above)");
        return problems;
    }

    // Each of Unity's messages the lowering runs, in a MonoBehaviour of its own that changes state in it: ported, it
    // is marked with the mark the lowering says, and nothing is left
    static List<string> PortMessages(List<MetadataReference> references)
    {
        var problems = new List<string>();
        var messages = Lowerer.MessageNames.Where(m => Lowerer.MarkFor(m) != null).OrderBy(m => m, StringComparer.Ordinal).ToList();
        if (messages.Count == 0)
            problems.Add("the lowering runs none of Unity's messages (Lowerer.MarkFor is null for each of Lowerer.MessageNames)");
        var request = new PortRequest { References = references };
        foreach (var m in messages)
        {
            string text = $"using UnityEngine;\n\npublic class Hears{m} : MonoBehaviour\n{{\n    public int heard;\n\n    void {Lowerer.MessageDeclared(m)}\n    {{\n        heard += 1;\n    }}\n}}\n";
            request.Sources.Add(new PortSource($"Hears{m}.cs", Encoding.UTF8.GetBytes(text), true, true));
        }
        var result = Porter.Port(request);
        foreach (var m in messages)
        {
            var file = result.Files.FirstOrDefault(f => f.Path == $"Hears{m}.cs");
            string text = file == null ? "" : PortDecode(file.After);
            string mark = Lowerer.MarkAttributeFor(m);
            // Marked, or in the simulation's own form where the lowering writes the same of that (Porter.Forms.cs)
            string heard = Lowerer.MessageHeard(m);
            string form = heard == null ? $"    [Simulate]\n    void {Lowerer.TickName}()\n" : $"    [{Lowerer.HandlerAttribute(heard)}]\n    void {Lowerer.HandlerName(heard)}({Lowerer.HandlerParameters(heard)})\n";
            if (!text.Contains($"    [{mark}]\n    void {Lowerer.MessageDeclared(m)}\n") && !text.Contains(form))
                problems.Add($"`{m}`: the lowering runs it marked [{mark}], and the porter didn't mark it so, or write it as `{form.Trim()}`; it wrote:\n{text}");
        }
        foreach (var left in result.Left)
            problems.Add($"{left.Path}:{string.Join(",", left.Lines)}: {left.Id}: {left.Message}");
        problems.AddRange(result.CSharpErrors.Select(e => $"{e.Path}:{e.Lines[0]}: {e.Id}: {e.Message}"));
        return problems;
    }

    static bool PortSimulated(INamedTypeSymbol type)
    {
        for (var b = type.BaseType; b != null; b = b.BaseType)
            if (b.Name == "SimulatedIdentity" && b.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah")
                return true;
        return false;
    }

    // A case's list of scripts (chosen.txt, named.txt), a path from its folder a line; null where it has none
    static HashSet<string> PortList(string dir, string name)
    {
        var path = Path.Combine(dir, name);
        if (!File.Exists(path))
            return null;
        return new HashSet<string>(File.ReadAllLines(path).Select(l => l.Trim()).Where(l => l.Length > 0), StringComparer.Ordinal);
    }

    // A script's text from its bytes: UTF-8, its byte order mark left out (the cases are UTF-8)
    static string PortDecode(byte[] bytes)
    {
        int skip = bytes.Length >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF ? 3 : 0;
        return Encoding.UTF8.GetString(bytes, skip, bytes.Length - skip);
    }

    // Where two files' bytes first part, as the line each has there (its ending and a byte order mark shown)
    static string FirstDifference(byte[] expected, byte[] got)
    {
        int at = 0;
        while (at < expected.Length && at < got.Length && expected[at] == got[at])
            at++;
        if (at == expected.Length && at == got.Length)
            return "the same";
        string Show(byte[] bytes)
        {
            int start = at;
            while (start > 0 && bytes[start - 1] != (byte)'\n')
                start--;
            int end = Math.Min(bytes.Length, at);
            while (end < bytes.Length && bytes[end] != (byte)'\n')
                end++;
            if (end < bytes.Length)
                end++;
            if (start >= bytes.Length)
                return "<end>";
            string line = Encoding.UTF8.GetString(bytes, start, end - start);
            return line.Replace("\uFEFF", "<BOM>").Replace("\r", "\\r").Replace("\n", "\\n");
        }
        int lineNumber = 1 + expected.Take(at).Count(b => b == (byte)'\n');
        return $"line {lineNumber}: expected `{Show(expected)}`, got `{Show(got)}`";
    }
}
