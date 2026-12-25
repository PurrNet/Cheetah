// A test of a reference and the read it guards, in one look. `target != null && target.health > 0` asks the World
// whether the entity has the component (`world.Has<Enemy>(tower.target)`) and then asks it for the component
// (`world.Get<Enemy>(tower.target)`): two looks for the entity, where a person writing Purr asks once,
// `world.TryGet<Enemy>(tower.target, out var target) && target.health > 0`. So the lowering writes that, wherever a
// test is followed by a read it guards:
//   - in one expression: `x != null && x.f > 0`, `x != null ? x.f : d`, `x?.f ?? d`, and the two turned round
//     (`x == null || x.f <= 0`, `x == null ? d : x.f`);
//   - an `if` and what it holds: `if (x != null) y = x.f;`, and a block whose reads are kept in a local
//     (Identity.Shared), which the test then declares;
//   - a guard and what follows it: `if (x == null) return;` and the local kept after it.
// Only where nothing between the test and the read can change what is read: the expression or the test only reads
// (OnlyReads), or the test is the last thing its line works out. Only of a component that is plain values alone,
// whose copy is its bytes (`TryGet` gives a copy its own lists, which `Get` does not). And only in a method that
// changes nothing through the World: there every read is a plain value to the schedule, where in one that changes
// other entities a `TryGet` is put off with all that follows it. And not in a line that
// names a row of a loop over a query the code is inside (`rowsNow`): purrc reads such a loop's guard for a bound on
// the row's numbers (`enemy.health < world.Get<Enemy>(x).health`), and the local a `TryGet` declares in the guard
// is no value it can work out before the loop.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // What a read through the World is of, by its text
        sealed class Looked
        {
            public string Wanted;   // The name a local that keeps it has
            public bool Plain;      // Its component is plain values alone
        }

        readonly Dictionary<string, Looked> looked = new Dictionary<string, Looked>(StringComparer.Ordinal);
        // The `if` lines whose test only reads
        readonly HashSet<Captured> calm = new HashSet<Captured>();
        // The lines that are a statement each, which only reads
        readonly HashSet<Captured> quiet = new HashSet<Captured>();
        readonly Dictionary<ITypeSymbol, bool> plainState = new Dictionary<ITypeSymbol, bool>(SymbolEqualityComparer.Default);

        bool Tests => code != null && code.World != Access.Write;

        // The rows of the loops over a query that the code being written is inside, innermost last (Identity.Entities,
        // `Found`; Identity.Tags, `TagLoop`; Lowerer.Linq.cs, `ChainForeach`)
        readonly List<string> rowsNow = new List<string>();

        bool NamesRow(string text) =>
            rowsNow.Any(row => Places(text, row).Any(at => at + row.Length >= text.Length || !(char.IsLetterOrDigit(text[at + row.Length]) || text[at + row.Length] == '_')));

        void Look(string text, Held held, string wanted)
        {
            if (!looked.ContainsKey(text))
                looked[text] = new Looked { Wanted = wanted, Plain = !held.Transform && held.Type != null && PlainState(held.Type, 0) };
        }

        // Whether a component's state is plain values alone: numbers, flags, enums, vectors, entities, and structs
        // of those. Text, a list, a map or a set is not, nor anything this does not know.
        bool PlainState(ITypeSymbol type, int depth)
        {
            if (type == null || depth > 6)
                return false;
            if (plainState.TryGetValue(type, out bool known))
                return known;
            bool plain = true;
            for (var t = type; plain && t != null && !IsIdentityBase(t) && t.SpecialType == SpecialType.None; t = t.BaseType)
                foreach (var field in t.GetMembers().OfType<IFieldSymbol>())
                {
                    if (field.IsStatic || field.IsConst || Has(field, "Local"))
                        continue;
                    if (!PlainValue(field.Type, depth))
                    {
                        plain = false;
                        break;
                    }
                }
            plainState[type] = plain;
            return plain;
        }

        bool PlainValue(ITypeSymbol type, int depth)
        {
            if (type == null)
                return false;
            if (type.TypeKind == TypeKind.Enum)
                return true;
            switch (type.SpecialType)
            {
                case SpecialType.System_Boolean:
                case SpecialType.System_Char:
                case SpecialType.System_SByte:
                case SpecialType.System_Byte:
                case SpecialType.System_Int16:
                case SpecialType.System_UInt16:
                case SpecialType.System_Int32:
                case SpecialType.System_UInt32:
                case SpecialType.System_Int64:
                case SpecialType.System_UInt64:
                case SpecialType.System_Single:
                case SpecialType.System_Double:
                    return true;
            }
            // A reference to an entity, and what is Unity's own, which is no part of the component
            if (IsIdentity(type) || IsIdentityBase(type) || IsUnityOwn(type))
                return true;
            if (!(type is INamedTypeSymbol named) || !type.IsValueType)
                return false;
            if (IsNullable(type))
                return PlainValue(named.TypeArguments[0], depth);
            if (IsUnity(named) || IsMathematics(named))
                return true;
            if (IsPlayerID(named))
                return true;
            if (named.ContainingNamespace?.ToDisplayString() == "PurrNet.Cheetah")
                return named.Name == "Entity";
            return PlainState(type, depth + 1);
        }

        // ---- The text of a line ----

        static bool At(string text, int at, string token) =>
            at >= 0 && at + token.Length <= text.Length && string.CompareOrdinal(text, at, token, 0, token.Length) == 0;

        static int AfterSpaces(string text, int at)
        {
            while (at < text.Length && text[at] == ' ')
                at++;
            return at;
        }

        // `?` and `:` of a choice, which the lowering writes with a space on each side (a `T?`, `??` and a named
        // argument's `:` have none before them)
        static bool Spaced(string text, int at, char c) =>
            text[at] == c && at > 0 && text[at - 1] == ' ' && at + 1 < text.Length && text[at + 1] == ' ';

        // Goes through `text` from `from`, outside brackets and written text, to the first place `stop` names: that
        // place, or where a bracket closes that was open before `from`, or the text's end; -1 where the text can't
        // be read (written text or a bracket that never closes).
        static int Outside(string text, int from, Func<int, bool> stop)
        {
            int depth = 0;
            for (int i = from; i < text.Length; i++)
            {
                char c = text[i];
                if (c == '"' || c == '\'')
                {
                    int close = i + 1;
                    while (close < text.Length && text[close] != c)
                        close += text[close] == '\\' ? 2 : 1;
                    if (close >= text.Length)
                        return -1;
                    i = close;
                }
                else if (c == '(' || c == '[' || c == '{')
                    depth++;
                else if (c == ')' || c == ']' || c == '}')
                {
                    if (depth == 0)
                        return i;
                    depth--;
                }
                else if (depth == 0 && stop(i))
                    return i;
            }
            return depth == 0 ? text.Length : -1;
        }

        // The parts of `text` between each `op` (`&&` or `||`) written outside brackets; null where it can't be read.
        static List<string> Operands(string text, string op)
        {
            var parts = new List<string>();
            for (int at = 0;;)
            {
                int next = Outside(text, at, i => At(text, i, op));
                if (next < 0 || next < text.Length && !At(text, next, op))
                    return null;
                parts.Add(text.Substring(at, next - at));
                if (next >= text.Length)
                    return parts;
                at = next + op.Length;
            }
        }

        // `world.Get<Enemy>(tower.target)` as its test, `world.Has<Enemy>(tower.target)`, and as the call that is
        // both, `world.TryGet<Enemy>(tower.target, out var `, to which a name and `)` are added.
        static bool TestForms(string get, out string has, out string tryGet)
        {
            has = tryGet = null;
            int dot = get.IndexOf('.');
            if (dot <= 0 || !get.EndsWith(")", StringComparison.Ordinal))
                return false;
            string kind = At(get, dot + 1, "GetPrevious<") ? "Previous" : At(get, dot + 1, "Get<") ? "" : null;
            if (kind == null)
                return false;
            string start = get.Substring(0, dot + 1), rest = get.Substring(dot + 4 + kind.Length);
            has = start + "Has" + kind + rest;
            tryGet = start + "TryGet" + kind + rest.Substring(0, rest.Length - 1) + ", out var ";
            return true;
        }

        // A test as it stands alone in a chain (`world.Has<Enemy>(tower.target)`, or the `TryGet` it was made): the
        // read it guards, and the local the `TryGet` declares.
        bool TestOf(string operand, out string get, out string declared)
        {
            get = declared = null;
            int dot = operand.IndexOf('.');
            if (dot <= 0 || !operand.EndsWith(")", StringComparison.Ordinal) || operand.Take(dot).Any(c => !NameStart(c)))
                return false;
            bool tried = At(operand, dot + 1, "TryGet");
            if (!tried && !At(operand, dot + 1, "Has"))
                return false;
            int word = dot + (tried ? 7 : 4);
            string kind = At(operand, word, "Previous<") ? "Previous" : At(operand, word, "<") ? "" : null;
            int open = operand.IndexOf(">(", StringComparison.Ordinal);
            if (kind == null || open < 0 || Outside(operand, open + 2, i => false) != operand.Length - 1)
                return false;
            string rest = operand.Substring(word + kind.Length);
            if (tried)
            {
                const string mark = ", out var ";
                int at = rest.LastIndexOf(mark, StringComparison.Ordinal);
                if (at < 0)
                    return false;
                declared = rest.Substring(at + mark.Length, rest.Length - at - mark.Length - 1);
                if (declared.Length == 0 || declared.Any(c => !NameStart(c)))
                    return false;
                rest = rest.Substring(0, at) + ")";
            }
            get = operand.Substring(0, dot + 1) + "Get" + kind + rest;
            return looked.TryGetValue(get, out var of) && of.Plain;
        }

        // ---- In one expression ----

        // Whether what stands before `at` makes what starts there an operand of its own: the start of the line, an
        // opening bracket, an assignment, `return`, a choice's mark, and `&&` or `||` where those are let.
        static bool Starts(string text, int at, bool and, bool or)
        {
            int b = at - 1;
            while (b >= 0 && text[b] == ' ')
                b--;
            if (b < 0)
                return true;
            switch (text[b])
            {
                case '(':
                case ',':
                    return true;
                case '?':
                case ':':
                    return Spaced(text, b, text[b]);
                case '&':
                    return and && b > 0 && text[b - 1] == '&';
                case '|':
                    return or && b > 0 && text[b - 1] == '|';
                case '=':
                    return b == 0 || "=!<>".IndexOf(text[b - 1]) < 0;
            }
            return b >= 5 && At(text, b - 5, "return") && (b == 5 || !NameStart(text[b - 6]));
        }

        // A statement's line whose expression only reads, with each test that is followed by the read it guards
        // made one look: `read` is what the statement reads through the World.
        string TestedOnce(string line, List<Gathered> read)
        {
            if (!Tests || line.IndexOf(".Has", StringComparison.Ordinal) < 0 || line.IndexOf("$\"", StringComparison.Ordinal) >= 0 || NamesRow(line))
                return line;
            foreach (var g in read)
            {
                if (!looked.TryGetValue(g.Text, out var of) || !of.Plain || !TestForms(g.Text, out string has, out string tryGet))
                    continue;
                for (int n = 0; n < 8 && TestedAt(line, g.Text, has, tryGet, of.Wanted) is string made; n++)
                    line = made;
            }
            return line;
        }

        // The first test of `has` in the line that a read of `get` follows under it, made a `TryGet` whose local
        // the reads under it name; null where there is none.
        string TestedAt(string line, string get, string has, string tryGet, string wanted)
        {
            foreach (int place in Places(line, has).ToList())
            {
                bool not = place > 0 && line[place - 1] == '!';
                int start = not ? place - 1 : place, end = place + has.Length, after = AfterSpaces(line, end);
                int from, to;
                if (!not && At(line, after, "&&"))
                {
                    // `there && ...`: the rest of the chain runs where it is there
                    if (!Starts(line, start, and: true, or: true))
                        continue;
                    from = after + 2;
                    to = Outside(line, from, i => At(line, i, "||") || Spaced(line, i, '?') || Spaced(line, i, ':') || line[i] == ',' || line[i] == ';');
                }
                else if (not && At(line, after, "||"))
                {
                    // `!there || ...`: the rest runs where it is there. After `&&` it would not be the chain's
                    // first (`a && !there || x` reads `x` where `a` is false)
                    if (!Starts(line, start, and: false, or: true))
                        continue;
                    from = after + 2;
                    to = Outside(line, from, i => Spaced(line, i, '?') || Spaced(line, i, ':') || line[i] == ',' || line[i] == ';');
                }
                else if (after < line.Length && Spaced(line, after, '?'))
                {
                    // `there ? a : b`: `a` runs where it is there, and `b` of the test turned round
                    if (!Starts(line, start, and: false, or: false))
                        continue;
                    int open = 0;
                    Func<int, bool> arm = i =>
                    {
                        if (Spaced(line, i, '?'))
                            open++;
                        else if (Spaced(line, i, ':') && open-- == 0)
                            return true;
                        return line[i] == ',' || line[i] == ';';
                    };
                    int colon = Outside(line, after + 1, arm);
                    if (colon < 0 || colon >= line.Length || !Spaced(line, colon, ':'))
                        continue;
                    from = not ? colon + 1 : after + 1;
                    open = 0;
                    to = not ? Outside(line, from, arm) : colon;
                }
                else
                    continue;
                if (to < from)
                    continue;
                string under = line.Substring(from, to - from);
                if (!Places(under, get).Any())
                    continue;
                string name = Fresh(wanted);
                code.Taken.Add(name);
                return line.Substring(0, place) + tryGet + name + ")" + line.Substring(end, from - end) + Named(under, get, name) + line.Substring(to);
            }
            return null;
        }

        // ---- An `if` and what it holds ----

        // `if (test) rest`, or `else if (test) rest`: where its test's brackets are.
        static bool Head(string text, out int open, out int close)
        {
            open = text.StartsWith("if (", StringComparison.Ordinal) ? 3 : text.StartsWith("else if (", StringComparison.Ordinal) ? 8 : -1;
            close = open < 0 ? -1 : Outside(text, open + 1, i => false);
            return open >= 0 && close > open && close < text.Length && text[close] == ')';
        }

        static bool Leaves(string rest) =>
            rest == "return;" || rest == "continue;" || rest == "break;" || rest.StartsWith("return ", StringComparison.Ordinal) && rest.EndsWith(";", StringComparison.Ordinal);

        // An `if` as it was just written, its first line at `head`: a test that only reads is noted for the reads
        // kept under it (TestedBlocks), and one statement on the `if`'s own line reads what the test found.
        void TestedHead(IfStatementSyntax i, List<Captured> lines, int head)
        {
            if (!Tests || head < 0 || head >= lines.Count || !lines[head].Text.StartsWith("if (", StringComparison.Ordinal) || !OnlyReads(i.Condition))
                return;
            calm.Add(lines[head]);
            if (i.Statement is BlockSyntax || lines.Count != head + 1 || !QuietStatement(i.Statement))
                return;
            string text = lines[head].Text;
            if (text.IndexOf("$\"", StringComparison.Ordinal) >= 0 || NamesRow(text) || !Head(text, out int open, out int close))
                return;
            string test = text.Substring(open + 1, close - open - 1), rest = text.Substring(close + 1);
            if (TestedRest(ref test, ref rest))
                lines[head].Text = text.Substring(0, open + 1) + test + ")" + rest;
        }

        // A test that only reads and the one statement it guards, which only reads what the test found: each test
        // whose read the statement names is made the look, and the statement names its local. False where none is.
        bool TestedRest(ref string test, ref string rest)
        {
            var parts = Chain(test, guard: false);
            if (parts == null)
                return false;
            bool changed = false;
            for (int k = 0; k < parts.Count; k++)
            {
                if (!TestOf(parts[k].Trim(), out string get, out string declared))
                    continue;
                // What the tests after it in the chain read of it is read where it is there, as the statement is
                bool later = parts.Skip(k + 1).Any(p => Places(p, get).Any());
                if (!later && !Places(rest, get).Any())
                    continue;
                if (declared == null)
                {
                    TestForms(get, out _, out string tryGet);
                    declared = Fresh(looked[get].Wanted);
                    code.Taken.Add(declared);
                    parts[k] = Padded(parts[k], tryGet + declared + ")");
                }
                for (int n = k + 1; n < parts.Count; n++)
                    parts[n] = Named(parts[n], get, declared);
                rest = Named(rest, get, declared);
                changed = true;
            }
            if (changed)
                test = string.Join("&&", parts);
            return changed;
        }

        // `if (there) rest`, written by the lowering itself for what may be missing (Lowerer.Maybe.cs): its test is
        // of what is the same worked out or not, and `rest` assigns or returns what the test found.
        string TestedLine(string there, string rest)
        {
            if (Tests && rest.IndexOf("$\"", StringComparison.Ordinal) < 0 && !NamesRow(there) && !NamesRow(rest))
                TestedRest(ref there, ref rest);
            return "if (" + there + ")" + rest;
        }

        // `operand` with the spaces it has around it, around `text`
        static string Padded(string operand, string text)
        {
            string trimmed = operand.Trim();
            int at = operand.IndexOf(trimmed, StringComparison.Ordinal);
            return operand.Substring(0, at) + text + operand.Substring(at + trimmed.Length);
        }

        // A test as the tests it is made of: those `&&` joins, which all hold where what the `if` holds runs, or,
        // for a guard, those `||` joins, none of which holds after it. Null where it is no such chain.
        static List<string> Chain(string test, bool guard)
        {
            if (Outside(test, 0, i => Spaced(test, i, '?')) != test.Length)
                return null;
            var either = Operands(test, "||");
            if (either == null || guard)
                return either;
            return either.Count == 1 ? Operands(test, "&&") : null;
        }

        // `var target = world.Get<Enemy>(tower.target);`, a read kept for the lines after it (Identity.Shared).
        bool KeptRead(string text, out string name, out string get)
        {
            name = get = null;
            int equals = text.IndexOf(" = ", StringComparison.Ordinal);
            if (!text.StartsWith("var ", StringComparison.Ordinal) || equals < 0 || !text.EndsWith(";", StringComparison.Ordinal))
                return false;
            name = text.Substring(4, equals - 4);
            get = text.Substring(equals + 3, text.Length - equals - 4);
            return sharedNames.Contains(name) && looked.TryGetValue(get, out var of) && of.Plain;
        }

        // A method's lines, once its reads are settled: a read kept at the top of what an `if` holds, or right after
        // a guard, is the test's own, where the test is the last thing its line works out or only reads.
        void TestedBlocks(List<Captured> lines)
        {
            if (!Tests)
                return;
            for (int i = 0; i < lines.Count; i++)
            {
                string text = lines[i].Text;
                if (text.IndexOf("$\"", StringComparison.Ordinal) >= 0 || !Head(text, out int open, out int close))
                    continue;
                string rest = text.Substring(close + 1).Trim();
                int depth = lines[i].Depth, kept, last;
                bool guard = rest.Length > 0;
                if (!guard)
                {
                    // What the `if` holds, in its brackets
                    kept = i + 2;
                    if (kept >= lines.Count || lines[i + 1].Text != "{" || lines[i + 1].Depth != depth)
                        continue;
                    last = kept;
                    while (last < lines.Count && !(lines[last].Depth == depth && lines[last].Text == "}"))
                        last++;
                }
                else
                {
                    // A guard: the read may come after other guards that only read
                    if (!Leaves(rest) || text.StartsWith("else", StringComparison.Ordinal))
                        continue;
                    kept = i + 1;
                    while (kept < lines.Count && lines[kept].Depth == depth && calm.Contains(lines[kept]) && Head(lines[kept].Text, out _, out int end)
                           && Leaves(lines[kept].Text.Substring(end + 1).Trim()))
                        kept++;
                    last = kept;
                    while (last < lines.Count && lines[last].Depth >= depth)
                        last++;
                }
                if (kept >= lines.Count || lines[kept].Depth != depth + (guard ? 0 : 1))
                    continue;
                var parts = Chain(text.Substring(open + 1, close - open - 1), guard);
                if (parts == null)
                    continue;
                string not = guard ? "!" : "", declared = null;
                if (!KeptRead(lines[kept].Text, out string name, out string get) || !TestForms(get, out string has, out string tryGet))
                {
                    // No read is kept there, but the line is one statement that only reads: what it reads of the
                    // tested reference is what the test found
                    if (!quiet.Contains(lines[kept]))
                        continue;
                    for (int k = 0; k < parts.Count; k++)
                    {
                        string part = parts[k].Trim();
                        if (!part.StartsWith(not, StringComparison.Ordinal) || !TestOf(part.Substring(not.Length), out string read, out string found)
                            || !Places(lines[kept].Text, read).Any())
                            continue;
                        if (found == null)
                        {
                            if (k != parts.Count - 1 && !calm.Contains(lines[i]))
                                continue;
                            TestForms(read, out _, out string asked);
                            found = Fresh(looked[read].Wanted);
                            code.Taken.Add(found);
                            parts[k] = Padded(parts[k], not + asked + found + ")");
                            text = text.Substring(0, open + 1) + string.Join(guard ? "||" : "&&", parts) + text.Substring(close);
                            lines[i].Text = text;
                            Head(text, out open, out close);
                        }
                        lines[kept].Text = Named(lines[kept].Text, read, found);
                    }
                    continue;
                }
                for (int k = 0; k < parts.Count && declared == null; k++)
                {
                    string part = parts[k].Trim();
                    if (part == not + has && (k == parts.Count - 1 || calm.Contains(lines[i])))
                    {
                        declared = name;
                        parts[k] = Padded(parts[k], not + tryGet + name + ")");
                        lines[i].Text = text.Substring(0, open + 1) + string.Join(guard ? "||" : "&&", parts) + text.Substring(close);
                    }
                    else if (part.StartsWith(not + tryGet, StringComparison.Ordinal) && part.EndsWith(")", StringComparison.Ordinal))
                    {
                        // The test is a `TryGet` already, which an expression of its own made it (TestedOnce)
                        string made = part.Substring(not.Length + tryGet.Length, part.Length - not.Length - tryGet.Length - 1);
                        if (made.Length > 0 && made.All(NameStart))
                            declared = made;
                    }
                }
                if (declared == null)
                    continue;
                lines.RemoveAt(kept);
                last--;
                for (int k = kept; declared != name && k < last && k < lines.Count; k++)
                    lines[k].Text = Renamed(lines[k].Text, name, declared);
            }
        }
    }
}
