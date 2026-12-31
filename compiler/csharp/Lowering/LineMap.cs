// The map written beside a lowered assembly's Purr (`<assembly>.purr.map`), which purrc reads to say everything of the
// game in the developer's C#: its errors, its schedule, its profile and a debugger's lines (compiler/src/lines_map.h).
// Unity's compile writes it (PurrAnalyzer) and Godot's build
// (purr-cs --line-map), both by this.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public static class LineMap
    {
        // `host`: the front end's id in frontends/registry.json. `path` gives a C# file's path as the map names it.
        public static string Of(LoweringResult result, string host, Func<string, string> path)
        {
            var text = new StringBuilder(result.Sources.Count * 64);
            text.Append("host\t").Append(host).Append('\n');
            var paths = new Dictionary<string, string>(StringComparer.Ordinal);
            string at(Location location)
            {
                var span = location.GetLineSpan();
                if (!paths.TryGetValue(span.Path, out var said))
                    paths[span.Path] = said = string.IsNullOrEmpty(span.Path) ? "" : path(span.Path);
                return "\t" + said + "\t" + (span.StartLinePosition.Line + 1).ToString(CultureInfo.InvariantCulture)
                    + "\t" + (span.StartLinePosition.Character + 1).ToString(CultureInfo.InvariantCulture) + "\n";
            }
            Location last = null;
            string lastAt = null;
            var entries = result.Sources.OrderBy(e => e.Key).ToList();
            foreach (var entry in entries)
            {
                if (entry.Value == null)
                {
                    // The first line after the game's own code: no C# wrote what follows
                    text.Append(entry.Key).Append("\t\t0\t0\n");
                    continue;
                }
                if (!ReferenceEquals(entry.Value, last))
                {
                    last = entry.Value;
                    lastAt = at(last);
                }
                text.Append(entry.Key).Append(lastAt);
            }
            foreach (var declared in Declarations(result.Purr))
            {
                // (one the lowering wrote itself has no line of its own: it is nobody's, and keeps its name)
                Location from = null;
                for (int line = declared.Line; line >= declared.First && from == null; line--)
                    result.Sources.TryGetValue(line, out from);
                if (from == null || !from.IsInSource || !(Named(declared, from) is (string name, SyntaxToken written)))
                    continue;
                text.Append("name\t").Append(declared.Space.Length == 0 ? "" : declared.Space + ".").Append(declared.Name).Append('\t').Append(name);
                text.Append(written.IsKind(SyntaxKind.None) ? "\n" : at(written.GetLocation()));
            }
            foreach (var said in result.SaidNames)
                text.Append("name\t").Append(said.Key).Append('\t').Append(said.Value).Append('\n');
            foreach (var (none, why) in result.Nothing.Select(n => (n.Key, n.Value)))
                text.Append("nothing").Append(at(none), 0, at(none).Length - 1).Append('\t').Append(why).Append('\n');
            return text.ToString();
        }

        // What the Purr declares before the lowering's own (a null source) that no C# is recorded for, which would be said
        // to be of the C# above it. There is none: the tests hold every game they lower to that
        public static IEnumerable<string> Unplaced(LoweringResult result)
        {
            int own = result.Sources.Where(e => e.Value == null).Select(e => e.Key).DefaultIfEmpty(int.MaxValue).Min();
            int first = result.Sources.Keys.DefaultIfEmpty(int.MaxValue).Min();
            foreach (var declared in Declarations(result.Purr))
                if (declared.Line >= first && declared.Line < own && !Enumerable.Range(declared.First, declared.Line - declared.First + 1).Any(result.Sources.ContainsKey))
                    yield return $"line {declared.Line}, {declared.Name}";
        }

        struct Declared
        {
            public string Space, Name;
            public bool Code; // A system, a handler, a command, a view or a function: no type
            public int First, Line; // ...with the attributes over it
        }

        static readonly string[] raises = { "_raise", "_call", "_subscribe", "_unsubscribe" };

        static readonly string[] types = { "component", "singleton", "struct", "input", "event", "enum" };

        // What the Purr declares, in the lowering's own layout: at the line's start, or 4 spaces in inside a namespace
        static IEnumerable<Declared> Declarations(string purr)
        {
            string space = "";
            int number = 0, attributes = 0; // The first line of those over the next
            foreach (var line in purr.Split('\n'))
            {
                number++;
                if (line.StartsWith("namespace ", StringComparison.Ordinal))
                {
                    space = line.Substring("namespace ".Length).Trim();
                    continue;
                }
                if (line.StartsWith("}", StringComparison.Ordinal))
                    space = "";
                int start = space.Length == 0 ? 0 : 4;
                if (line.Length > start && line[start] == '[')
                {
                    if (attributes == 0) attributes = number;
                    continue;
                }
                int first = attributes == 0 ? number : attributes;
                attributes = 0;
                if (line.Length <= start || start > 0 && !line.StartsWith("    ", StringComparison.Ordinal) || !char.IsLetter(line[start]) && line[start] != '(' && line[start] != '_')
                    continue;
                if (NameIn(line, start, out var code) is string name)
                    yield return new Declared { Space = space, Name = name, Code = code, First = first, Line = number };
            }
        }

        static bool InName(char c) => char.IsLetterOrDigit(c) || c == '_';

        static string NameIn(string line, int start, out bool code)
        {
            code = true;
            for (int i = start; i < line.Length; i++)
            {
                if (line[i] == '=' || line[i] == '{' || line[i] == '/')
                    break;
                if (line[i] != '(')
                    continue;
                // The parameters are after a name (`Walker_Walk(`, `First<T>(`); an event's or a command's own parentheses
                // and a tuple's are not
                int end = i;
                if (end > start && line[end - 1] == '>')
                {
                    for (int depth = 0; end > start;)
                    {
                        end--;
                        if (line[end] == '>') depth++;
                        else if (line[end] == '<' && --depth == 0) break;
                    }
                }
                int from = end;
                while (from > start && InName(line[from - 1])) from--;
                var word = line.Substring(from, end - from);
                if (word.Length > 0 && from > start && word != "event" && word != "command" && word != "query")
                    return word;
                for (int depth = 0; i < line.Length; i++)
                {
                    if (line[i] == '(') depth++;
                    else if (line[i] == ')' && --depth == 0) break;
                }
            }
            code = false;
            var words = line.Substring(start).Split(new[] { ' ' }, 6);
            for (int i = 0; i + 1 < words.Length && i < 4; i++)
            {
                if (Array.IndexOf(types, words[i]) < 0)
                    continue;
                int length = 0;
                while (length < words[i + 1].Length && InName(words[i + 1][length])) length++;
                return length > 0 ? words[i + 1].Substring(0, length) : null;
            }
            return null;
        }

        // What the C# calls it: the method, the property or the type it was lowered from, by its whole name, and where
        // that name is written. A declaration the lowering made of one line of a method (a View's, a lambda's) is that
        // method's, and is where that line is: no place of its own here, where the map's line has it
        static (string, SyntaxToken)? Named(Declared declared, Location from)
        {
            var node = from.SourceTree.GetRoot().FindToken(from.SourceSpan.Start).Parent;
            // How an event is raised and heard, and what a delegate runs, is the lowering's own
            string called = node.AncestorsAndSelf().OfType<MethodDeclarationSyntax>().FirstOrDefault()?.Identifier.ValueText ?? "";
            if (Array.Exists(raises, r => declared.Code && declared.Name.EndsWith(r, StringComparison.Ordinal) && !called.EndsWith(r, StringComparison.Ordinal)))
                return null;
            // What a field's initializer says to run (a behavior tree): the field, and its Run
            if (node is VariableDeclaratorSyntax field && field.Parent?.Parent is FieldDeclarationSyntax && field.Parent.Parent.Parent is BaseTypeDeclarationSyntax holder
                && declared.Name.StartsWith(holder.Identifier.ValueText + "_" + field.Identifier.ValueText + "_", StringComparison.Ordinal))
                return (Whole(holder, ".", true) + "." + field.Identifier.ValueText + (declared.Name.EndsWith("_Run", StringComparison.Ordinal) ? ".Run" : ""), field.Identifier);
            if (!declared.Code)
            {
                foreach (var type in node.AncestorsAndSelf().OfType<BaseTypeDeclarationSyntax>())
                {
                    if (declared.Name == type.Identifier.ValueText || declared.Name == Whole(type, "_", false))
                        return (Whole(type, ".", true), type.Identifier);
                }
                return null;
            }
            var member = node.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().FirstOrDefault(m => !(m is BaseTypeDeclarationSyntax || m is BaseNamespaceDeclarationSyntax));
            SyntaxToken name;
            switch (member)
            {
                case MethodDeclarationSyntax method: name = method.Identifier; break;
                case PropertyDeclarationSyntax property: name = property.Identifier; break;
                case ConstructorDeclarationSyntax made: name = made.Identifier; break;
                case OperatorDeclarationSyntax does: name = does.OperatorToken; break;
                case ConversionOperatorDeclarationSyntax does: name = does.OperatorKeyword; break;
                case IndexerDeclarationSyntax indexer: name = indexer.ThisKeyword; break;
                // A lambda a field is given
                case BaseFieldDeclarationSyntax given when node.AncestorsAndSelf().OfType<EqualsValueClauseSyntax>().LastOrDefault()?.Parent is VariableDeclaratorSyntax holds:
                    name = holds.Identifier; break;
                // What the lowering writes of a class itself (its coroutines stopped as its object is turned off): the class
                case null when node.AncestorsAndSelf().OfType<BaseTypeDeclarationSyntax>().FirstOrDefault() is BaseTypeDeclarationSyntax own
                        && declared.Name.StartsWith(Whole(own, "_", false) + "_", StringComparison.Ordinal):
                    return (Whole(own, ".", true), own.Identifier);
                default: return null;
            }
            if (!(member.Parent is BaseTypeDeclarationSyntax of))
                return null;
            var written = from.SourceSpan.Start <= name.SpanStart ? name : default;
            // A base class's method as it runs for a class under it (`Dog_Bark` of `Animal.Bark`): that class's
            string its = "_" + name.ValueText;
            if (declared.Name.EndsWith(its, StringComparison.Ordinal) && !declared.Name.StartsWith(Whole(of, "_", false) + "_", StringComparison.Ordinal)
                && declared.Name.Length > its.Length && !declared.Name.StartsWith(of.Identifier.ValueText + "_", StringComparison.Ordinal))
                return ((declared.Space.Length == 0 ? "" : declared.Space + ".") + declared.Name.Substring(0, declared.Name.Length - its.Length) + "." + name.ValueText, written);
            return (Whole(of, ".", true) + "." + name.ValueText, written);
        }

        static string Whole(SyntaxNode type, string between, bool space)
        {
            var name = "";
            for (var node = type; node != null; node = node.Parent)
            {
                if (node is BaseTypeDeclarationSyntax t) name = t.Identifier.ValueText + (name.Length == 0 ? "" : between + name);
                else if (space && node is BaseNamespaceDeclarationSyntax n) name = n.Name.ToString() + "." + name;
            }
            return name;
        }
    }
}
