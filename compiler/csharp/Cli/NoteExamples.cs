// A page's examples, held to what the lowering gives.
//   purr-cs --note-examples <folder> [--update]
// The folder is a test of `purr-cs --tests` like any other (its .purr.expected, its threads.expected), and has an
// `examples.md`, a page of examples as a developer reads them. Every
// top-level class or struct of every ```csharp block of it is a file of the folder, `<Name>.cs`: the
// page's text to the letter, under the usings below (--update writes the files from the page). So what the page shows
// is what is lowered and compiled. A block's own `using` lines, above its first class, go above those in each of its
// classes' files, so an example that needs `System` or `UnityEngine.UI` says so in the page. An attribute on a line
// of its own above a class (`[Serializable]`) is the first line of that class's file. A comment above a method that starts `// system (`, `// event(`, `// command(` or
// `// view (` is the Purr pinned for that method, its name aside (`// async event(` above one that waits, a message
// that returns IEnumerator); what follows a colon after it says the method's threads (`across threads`, `on one
// thread`, `once`), as its line of threads.expected does.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

static partial class Program
{
    const string NoteUsings = "using PurrNet.Cheetah;\nusing UnityEngine;\nusing static PurrNet.Cheetah.Match;\n\n";

    sealed class NoteExample
    {
        public string Name;
        public List<string> Usings = new List<string>();
        public List<string> Lines = new List<string>();
    }

    static int NoteExamples(string dir, bool update)
    {
        var problems = new List<string>();
        string name = Path.GetFileName(Path.GetFullPath(dir).TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        var examples = ExamplesOf(File.ReadAllText(Path.Combine(dir, "examples.md")).Replace("\r\n", "\n").Split('\n'), problems);
        if (examples.Count == 0)
            problems.Add($"examples.md has no example: a ```csharp block with a `public class`");

        // Each example is a file, to the letter
        foreach (var example in examples)
        {
            string file = Path.Combine(dir, example.Name + ".cs"), text = string.Concat(example.Usings.Select(u => u + "\n")) + NoteUsings + string.Join("\n", example.Lines) + "\n";
            if (update)
                File.WriteAllText(file, text);
            else if (!File.Exists(file))
                problems.Add($"{example.Name}.cs is no file of the folder, and examples.md has `{example.Name}`: `purr-cs --note-examples <folder> --update` writes the files from it");
            else
            {
                var has = File.ReadAllText(file).Replace("\r\n", "\n").Split('\n');
                var wants = text.Split('\n');
                int at = Enumerable.Range(0, Math.Max(has.Length, wants.Length)).FirstOrDefault(i => i >= has.Length || i >= wants.Length || has[i] != wants[i], -1);
                if (at >= 0)
                    problems.Add($"{example.Name}.cs differs from examples.md at its line {at + 1}: the page has `{(at < wants.Length ? wants[at] : "")}`, the file `{(at < has.Length ? has[at] : "")}`. Change the page and write the files from it (`purr-cs --note-examples <folder> --update`)");
            }
        }
        foreach (var file in Directory.GetFiles(dir, "*.cs").Select(Path.GetFileNameWithoutExtension).Where(f => f != "Support" && !examples.Any(e => e.Name == f)))
        {
            if (update)
                File.Delete(Path.Combine(dir, file + ".cs"));
            else
                problems.Add($"{file}.cs is in the folder and no example of examples.md: what the examples leave out goes in Support.cs");
        }

        // Each comment that says a method's Purr says what is pinned for it
        var purrFile = Directory.GetFiles(dir, "*.purr.expected").FirstOrDefault();
        var purr = purrFile == null ? new string[0] : File.ReadAllLines(purrFile);
        var threadsFile = Path.Combine(dir, "threads.expected");
        var threads = File.Exists(threadsFile) ? File.ReadAllLines(threadsFile) : new string[0];
        if (purrFile == null && !update)
            problems.Add("the folder has no .purr.expected, which the examples' comments are held to");
        foreach (var example in examples)
        {
            for (int i = 0; purrFile != null && i < example.Lines.Count; i++)
            {
                // (`async event(...)` above a handler that waits, which in an identity is a message that returns IEnumerator)
                var comment = Regex.Match(example.Lines[i], @"^\s*// (?:async )?((system|view) \(|(event|command)\()");
                if (!comment.Success)
                    continue;
                string text = example.Lines[i].Trim().Substring(3), kind = comment.Groups[2].Success ? comment.Groups[2].Value : comment.Groups[3].Value;
                if (text.StartsWith("async ", StringComparison.Ordinal))
                    kind = "async " + kind;
                var method = example.Lines.Skip(i + 1).Take(4).Select(l => Regex.Match(l, @"\b(?:void|PurrTask|IEnumerator)\s+(\w+)\s*\(")).FirstOrDefault(m => m.Success);
                if (method == null)
                {
                    problems.Add($"{example.Name}: `{text}` is above no method");
                    continue;
                }
                string purrName = example.Name + "_" + method.Groups[1].Value;
                // The signature: one group in parentheses after `system` or `view`, two for `event(...)` and `command(...)`
                int end = Groups(text, kind.EndsWith("system", StringComparison.Ordinal) || kind.EndsWith("view", StringComparison.Ordinal) ? 1 : 2);
                string rest = end < 0 ? "" : text.Substring(end).Trim();
                if (end < 0 || rest.Length > 0 && !rest.StartsWith(":", StringComparison.Ordinal))
                {
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: its comment is the Purr's parameters, then a colon and what it says of the threads: `{text}`");
                    continue;
                }
                string signature = text.Substring(0, end);
                string written = purr.Select(l => l.Trim()).FirstOrDefault(l => l.StartsWith(kind, StringComparison.Ordinal) && (l.Contains(" " + purrName + "(")));
                if (written == null)
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: its comment says `{signature}`, and the Purr pinned has no {kind} `{purrName}`");
                else if (written.Replace(" " + purrName + "(", " (") != signature)
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: its comment says `{signature}`, and it lowers to `{written}`");
                if (rest.Length == 0)
                    continue;
                string claim = rest.Substring(1).Trim(), line = threads.FirstOrDefault(l => l.StartsWith(purrName + " (", StringComparison.Ordinal));
                string word = claim.StartsWith("across threads", StringComparison.Ordinal) ? "across threads" : claim.StartsWith("on one thread", StringComparison.Ordinal) ? "on one thread"
                    : claim.StartsWith("once", StringComparison.Ordinal) ? "(once" : null;
                if (word == null)
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: what follows the colon starts with `across threads`, `on one thread` or `once`, as the schedule says it: `{claim}`");
                else if (line == null)
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: its comment says `{claim}`, and threads.expected has no line for `{purrName}`");
                else if (!line.Contains(word))
                    problems.Add($"{example.Name}.{method.Groups[1].Value}: its comment says `{claim}`, and purrc says `{line}`");
            }
        }
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0 ? 0 : 1;
    }

    // Where the text's first `count` groups in parentheses end, or -1.
    static int Groups(string text, int count)
    {
        int depth = 0;
        for (int i = 0; i < text.Length; i++)
        {
            if (text[i] == '(')
                depth++;
            else if (text[i] == ')' && --depth == 0 && --count == 0)
                return i + 1;
        }
        return -1;
    }

    // The top-level classes and structs of the ```csharp blocks under a heading, up to the next heading of its level.
    static List<NoteExample> ExamplesOf(string[] lines, List<string> problems)
    {
        var examples = new List<NoteExample>();
        bool inside = false;
        NoteExample current = null;
        var usings = new List<string>();
        var attributes = new List<string>();
        foreach (string line in lines)
        {
            if (!inside)
            {
                inside = line.StartsWith("```csharp", StringComparison.Ordinal);
                usings.Clear();
                continue;
            }
            if (line.StartsWith("```", StringComparison.Ordinal))
            {
                if (current != null)
                    problems.Add($"`{current.Name}` isn't closed by a `}}` at a line's start before its block ends");
                inside = false;
                current = null;
                continue;
            }
            var declared = Regex.Match(line, @"^public (static |partial |sealed )*(class|struct) (\w+)");
            if (current == null && declared.Success)
            {
                current = new NoteExample { Name = declared.Groups[3].Value, Usings = usings.ToList() };
                current.Lines.AddRange(attributes);
                attributes.Clear();
                if (examples.Any(e => e.Name == current.Name))
                    problems.Add($"`{current.Name}` is an example twice: each is a file named after it");
            }
            if (current == null)
            {
                // The block's own usings, which each of its classes' files starts with (an alias too: `using
                // Transform = UnityEngine.Transform;`)
                if (Regex.IsMatch(line, @"^using (\w+ = )?[\w.]+;$"))
                {
                    if (!NoteUsings.Contains(line + "\n"))
                        usings.Add(line);
                    continue;
                }
                // An attribute of the class that follows, on a line of its own (`[Serializable]`): the class's first line
                if (Regex.IsMatch(line, @"^\[[\w., ()]+\]$"))
                {
                    attributes.Add(line);
                    continue;
                }
                if (line.Trim().Length > 0)
                    problems.Add($"a line of an example is outside every class: `{line}`");
                continue;
            }
            current.Lines.Add(line);
            if (line == "}")
            {
                examples.Add(current);
                current = null;
            }
        }
        return examples;
    }
}
