// C#'s statements the simulation's language writes another way: `do ... while`, several locals in one statement,
// a `for` that declares several, and `ref` locals. Tuples are Lowerer.Forms.Tuples.cs, local functions
// Lowerer.Forms.Functions.cs, the patterns of `switch` and `is` Lowerer.Forms.Patterns.cs

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A statement of these forms, written; false for any other.
        bool FormStatement(StatementSyntax s, int depth)
        {
            // A collection the loop changes, where C# throws (Lowerer.Collections.Methods.cs)
            if (s is CommonForEachStatementSyntax loop)
                LoopChangeHint(loop);
            switch (s)
            {
                case DoStatementSyntax d:
                    Do(d, depth);
                    return true;
                case LocalFunctionStatementSyntax lf:
                    LocalFunctionStatement(lf);
                    return true;
                case ForEachVariableStatementSyntax fv:
                    if (!LoopOverOld(fv, depth)) // (Lowerer.Collections.cs)
                        ForEachDeconstructed(fv, depth);
                    return true;
                case LocalDeclarationStatementSyntax d when d.Declaration.Type is RefTypeSyntax:
                    RefLocals(d, depth);
                    return true;
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count > 1 && !d.UsingKeyword.IsKind(SyntaxKind.UsingKeyword):
                    SeveralLocals(d, depth);
                    return true;
                case LocalDeclarationStatementSyntax d when ChainedDeclaration(d, depth): // `int a = b = 0;`
                    return true;
                case ForStatementSyntax f when f.Declaration != null && f.Declaration.Variables.Count > 1 || f.Initializers.Count > 1 || f.Incrementors.Count > 1
                    || f.Initializers.Concat(f.Incrementors).Any(StepWritten):
                    ForSeveral(f, depth);
                    return true;
                case SwitchStatementSyntax sw when SwitchTested(sw, depth):
                    return true;
                // `list.Capacity = n;` says nothing (Lowerer.Collections.Methods.cs)
                case ExpressionStatementSyntax e when CapacitySet(e, depth):
                    return true;
            }
            return false;
        }

        // ---- Names the forms write ----

        // A local's name that nothing the code can name has, nor the simulation's language: `wanted`, with a number
        // where that's taken. The same node asking for the same name is given the one it was given before (an
        // identity's code is lowered where it is studied and again where it is written).
        readonly Dictionary<(SyntaxNode, string), string> formLocals = new Dictionary<(SyntaxNode, string), string>();
        readonly Dictionary<SyntaxNode, HashSet<string>> formTaken = new Dictionary<SyntaxNode, HashSet<string>>();

        string FormLocal(SyntaxNode at, string wanted)
        {
            if (formLocals.TryGetValue((at, wanted), out var known))
                return known;
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().FirstOrDefault() ?? at;
            if (!formTaken.TryGetValue(member, out var taken))
                formTaken[member] = taken = new HashSet<string>(StringComparer.Ordinal);
            string name = wanted;
            for (int n = 2; taken.Contains(name) || IsLanguages(name)
                || member.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == name)
                || model.LookupSymbols(at.SpanStart, name: name).Length > 0 || code != null && code.Taken.Contains(name); n++)
                name = wanted + n;
            taken.Add(name);
            code?.Taken.Add(name);
            formLocals[(at, wanted)] = name;
            return name;
        }

        // ---- do ... while ----

        // `do { body } while (c);` is `while (true) { body; if (!c) break; }`. Where the body has a `continue` of the
        // loop's, which in C# goes to the test, the loop is one whose first turn is taken before the test is asked:
        // `{ mut bool first = true; while (first || c) { first = false; body } }`.
        void Do(DoStatementSyntax d, int depth)
        {
            var body = d.Statement is BlockSyntax block ? block.Statements : (IReadOnlyList<StatementSyntax>)new[] { d.Statement };
            if (!ContinuesLoop(d.Statement))
            {
                Line(depth, "while (true)");
                Line(depth, "{");
                Statements(body, depth + 1);
                From(d.Condition);
                var tested = new List<string>();
                string condition = WithAhead(d.Condition, tested, () => Condition(d.Condition));
                foreach (var read in tested)
                    Line(depth + 1, read);
                string stop = Negated(condition);
                if (stop == "true")
                    Line(depth + 1, "break;");
                else if (stop != "false")
                    Line(depth + 1, "if (" + stop + ") break;");
                Line(depth, "}");
                return;
            }
            string first = FormLocal(d, "first");
            Line(depth, "{");
            Line(depth + 1, "mut bool " + first + " = true;");
            From(d.Condition);
            string again = Condition(d.Condition);
            Line(depth + 1, "while (" + first + " || " + (IsAtom(again) ? again : "(" + again + ")") + ")");
            Line(depth + 1, "{");
            Line(depth + 2, first + " = false;");
            Statements(body, depth + 2);
            Line(depth + 1, "}");
            Line(depth, "}");
        }

        // Whether a loop's body has a `continue` of its own loop's (not one of a loop, a lambda or a local function
        // inside it).
        static bool ContinuesLoop(StatementSyntax body) =>
            body is ContinueStatementSyntax || !IsLoopOrFunction(body) && HasOwnContinue(body);

        static bool HasOwnContinue(SyntaxNode node)
        {
            foreach (var child in node.ChildNodes())
            {
                if (child is ContinueStatementSyntax)
                    return true;
                if (!IsLoopOrFunction(child) && HasOwnContinue(child))
                    return true;
            }
            return false;
        }

        static bool IsLoopOrFunction(SyntaxNode node) =>
            node is ForStatementSyntax || node is CommonForEachStatementSyntax || node is WhileStatementSyntax || node is DoStatementSyntax
            || node is AnonymousFunctionExpressionSyntax || node is LocalFunctionStatementSyntax;

        // A condition's opposite, as short as Purr reads it: `!done`, `!(a && b)`, `ready` for `!ready`.
        static string Negated(string condition)
        {
            if (condition == "true")
                return "false";
            if (condition == "false")
                return "true";
            if (condition.StartsWith("!", StringComparison.Ordinal) && !condition.StartsWith("!=", StringComparison.Ordinal) && IsAtom(condition.Substring(1)))
                return condition.Substring(1);
            return IsAtom(condition) ? "!" + condition : "!(" + condition + ")";
        }

        // Whether Purr's text is one operand, which `!` can go before as it is: a name, a member, a call, an element,
        // something in parentheses. Text in quotes is skipped.
        static bool IsAtom(string text)
        {
            if (string.IsNullOrEmpty(text))
                return false;
            int depth = 0;
            for (int i = 0; i < text.Length; i++)
            {
                char c = text[i];
                if (c == '"' || c == '\'')
                {
                    for (i++; i < text.Length && text[i] != c; i++)
                        if (text[i] == '\\')
                            i++;
                    continue;
                }
                if (c == '(' || c == '[' || c == '{')
                    depth++;
                else if (c == ')' || c == ']' || c == '}')
                    depth--;
                else if (depth == 0 && !(char.IsLetterOrDigit(c) || c == '_' || c == '.'))
                    return false;
            }
            return depth == 0 && (char.IsLetter(text[0]) || text[0] == '_' || text[0] == '(');
        }

        // ---- Several locals in one statement ----

        // `int a = 1, b = 2;` is a statement for each.
        void SeveralLocals(LocalDeclarationStatementSyntax d, int depth)
        {
            for (int i = 0; i < d.Declaration.Variables.Count; i++)
            {
                var v = d.Declaration.Variables[i];
                if (code != null && model.GetDeclaredSymbol(v) is ILocalSymbol named
                    && (code.Aliases.ContainsKey(named) || code.TransformAliases.Contains(named) || code.Lookups.ContainsKey(named)))
                {
                    RefuseAt(v, "PCS0101", $"Declare `{v.Identifier.ValueText}` on its own line: `var {v.Identifier.ValueText} = {v.Initializer?.Value.ToString() ?? "..."};`");
                    continue;
                }
                int one = i;
                var first = new List<string>();
                var back = DataGiven(v, depth); // (Lowerer.Data.Changed.cs)
                var declared = WithAhead(v, first, () => Declaration(d.Declaration, allowMut: true, one));
                foreach (var read in first)
                    Line(depth, read);
                if (declared != null)
                    Line(depth, declared + ";");
                back?.Invoke();
            }
        }

        // Whether a step of a loop is more than one line
        bool StepWritten(ExpressionSyntax step) => ChainedIn(step) != null || AnglesLetGo(step, true).Count > 0;

        // `for (int i = 0, j = n - 1; i < j; i++, j--)`: Purr's `for` declares one local and takes one step, so the
        // locals are declared (or the starts made) before the loop, in a block that ends with it; one step is the
        // loop's, and several are taken at the top of each turn but the first, where a `continue` goes too:
        // `{ mut bool first = true; while (true) { if (!first) { i++; j--; } first = false; if (!(i < j)) break; ... } }`.
        void ForSeveral(ForStatementSyntax f, int depth)
        {
            Line(depth, "{");
            if (f.Declaration != null)
                for (int i = 0; i < f.Declaration.Variables.Count; i++)
                {
                    var declared = Declaration(f.Declaration, allowMut: true, i);
                    if (declared != null)
                        Line(depth + 1, declared + ";");
                }
            foreach (var start in f.Initializers)
                ExpressionStatement(start, depth + 1);
            string condition = f.Condition != null ? Condition(f.Condition) : "true";
            if (f.Incrementors.Count <= 1 && !f.Incrementors.Any(StepWritten))
            {
                Embedded("for (; " + (f.Condition != null ? condition : "") + "; " + string.Join("", f.Incrementors.Select(Expression)) + ")", f.Statement, depth + 1);
                Line(depth, "}");
                return;
            }
            string first = FormLocal(f, "first");
            Line(depth + 1, "mut bool " + first + " = true;");
            Line(depth + 1, "while (true)");
            Line(depth + 1, "{");
            Line(depth + 2, "if (!" + first + ")");
            Line(depth + 2, "{");
            foreach (var step in f.Incrementors)
            {
                ExpressionStatement(step, depth + 3);
                LetAnglesGo(step, depth + 3, true);
            }
            Line(depth + 2, "}");
            Line(depth + 2, first + " = false;");
            string stop = Negated(condition);
            if (stop != "false")
                Line(depth + 2, "if (" + stop + ") break;");
            if (f.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 2);
            else
                Statement(f.Statement, depth + 2);
            Line(depth + 1, "}");
            Line(depth, "}");
        }

        // ---- ref locals ----

        // `ref var e = ref enemies[i];` names the place: each use of `e` is `enemies[i]`, as Purr writes a place
        // where it is read and written. An index that is changed while `e` is in scope is kept as it was first.
        void RefLocals(LocalDeclarationStatementSyntax d, int depth)
        {
            foreach (var v in d.Declaration.Variables)
            {
                if (!(model.GetDeclaredSymbol(v) is ILocalSymbol local))
                    continue;
                if (!(v.Initializer?.Value is RefExpressionSyntax given))
                {
                    RefuseAt(v, "PCS0201", $"The `ref` local `{v.Identifier.ValueText}` needs a value: `ref var {v.Identifier.ValueText} = ref items[i];`");
                    continue;
                }
                if (RefPlaceRefused(given.Expression, local, v) is string why)
                {
                    RefuseAt(given, "PCS0201", why);
                    continue;
                }
                var hoisted = new List<string>();
                // (`ref var cell = ref Rows()[1];`: the call is made once)
                string place = IsGiven(given.Expression) ? Named(Chain(given.Expression).Last(), hoisted.Add, () => RefPlace(given.Expression, d, v, hoisted)) : RefPlace(given.Expression, d, v, hoisted);
                foreach (var line in hoisted)
                    Line(depth, line);
                borrows[local] = place;
                Because(AnotherName);
            }
        }

        // Why a `ref` local can't name its place in the simulation's code, or null where it can.
        string RefPlaceRefused(ExpressionSyntax place, ILocalSymbol local, VariableDeclaratorSyntax v)
        {
            string name = v.Identifier.ValueText;
            var stripped = Strip(place);
            if (stripped is ConditionalExpressionSyntax)
                return $"The `ref` local `{name}` can't choose between two places. Use an `if` for each, or store the index and use `items[index]`.";
            if (stripped is InvocationExpressionSyntax)
                return $"Methods can't return by `ref` in simulated code. Use the element directly: `ref var {name} = ref items[i];`";
            if (ThroughIdentity(place))
                return $"The `ref` local `{name}` can't refer to another entity's field. Use `{place}` directly.";
            var root = Root(stripped);
            var rootSymbol = model.GetSymbolInfo(root).Symbol;
            if (code?.Identity != null && (root is ThisExpressionSyntax || rootSymbol is IFieldSymbol field && !field.IsStatic || rootSymbol is IPropertySymbol property && !property.IsStatic))
                return $"The `ref` local `{name}` can't refer to a field of this class. Use `{place}` directly.";
            // `e = ref other;` points the local elsewhere, which a name for one place can't follow
            var scope = v.Ancestors().FirstOrDefault(n => n is BlockSyntax || n is SwitchSectionSyntax) ?? v.Parent;
            if (scope.Under<AssignmentExpressionSyntax>().Any(a => a.Right is RefExpressionSyntax && Strip(a.Left) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local)))
                return $"The `ref` local `{name}` can't be pointed at something else later. Declare a new `ref` local.";
            // An array's local given another array later: the place was the first array's
            if (rootSymbol is ILocalSymbol holder && holder.Type.IsReferenceType && !Same(holder, local) && Reassigned(holder))
                return $"`{holder.Name}` is replaced later, so `{name}` can't refer into it. Copy the value (`var {name} = {place};`) and write it back after changing it.";
            return null;
        }

        // The place's text, with an index changed in the local's scope kept in a local of its own first.
        string RefPlace(ExpressionSyntax place, LocalDeclarationStatementSyntax d, VariableDeclaratorSyntax v, List<string> hoisted)
        {
            var scope = d.Parent;
            var changing = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var target in Writes(scope))
                if (target.SpanStart > d.Span.End && model.GetSymbolInfo(Root(target)).Symbol is ISymbol written)
                    changing.Add(written);
            bool Steady(ExpressionSyntax e) =>
                Calm(e) && !e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => model.GetSymbolInfo(id).Symbol is ISymbol s && changing.Contains(s));
            if (!place.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().Any(el => el.ArgumentList.Arguments.Any(a => !Steady(a.Expression))))
                return Expression(place);
            string Lowered(ExpressionSyntax e)
            {
                switch (e)
                {
                    case ParenthesizedExpressionSyntax p:
                        return Lowered(p.Expression);
                    case ElementAccessExpressionSyntax el when !el.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().All(inner => inner.ArgumentList.Arguments.All(a => Steady(a.Expression))):
                        var indexes = new List<string>();
                        foreach (var a in el.ArgumentList.Arguments)
                        {
                            if (Steady(a.Expression))
                            {
                                indexes.Add(Expression(a.Expression));
                                continue;
                            }
                            string kept = FormLocal(a, v.Identifier.ValueText + "Index");
                            hoisted.Add(KeptIn(kept, a.Expression, Expression(a.Expression)));
                            indexes.Add(kept);
                        }
                        return Lowered(el.Expression) + "[" + string.Join(", ", indexes) + "]";
                    case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is IFieldSymbol f && !f.IsStatic
                        && m.Under<ElementAccessExpressionSyntax>().Any(el => el.ArgumentList.Arguments.Any(a => !Steady(a.Expression)))
                        && (f.DeclaringSyntaxReferences.Length > 0 || f.Name is "x" or "y" or "z" or "w"):
                        return Lowered(m.Expression) + "." + f.Name;
                }
                return Expression(e);
            }
            return Lowered(place);
        }

        // The places a write reaches: a tuple assigned to is each of its places, and a place written through a `ref`
        // local is that place too (Writes).
        IEnumerable<ExpressionSyntax> Written(ExpressionSyntax target, int depth = 0)
        {
            if (target is TupleExpressionSyntax tuple)
            {
                // (a local declared in it is given its first value, no write)
                foreach (var argument in tuple.Arguments.Where(a => !(a.Expression is DeclarationExpressionSyntax)))
                    foreach (var place in Written(argument.Expression, depth))
                        yield return place;
                yield break;
            }
            yield return target;
            // (the body may be another file's than the one being lowered: a method the facts reach)
            if (depth < 8 && Root(target) is IdentifierNameSyntax id && MayHave(id.SyntaxTree, "ref") && ModelOf(id).GetSymbolInfo(id).Symbol is ILocalSymbol local && local.IsRef
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax declared && declared.SyntaxTree == id.SyntaxTree
                && declared.Initializer?.Value is RefExpressionSyntax given)
                foreach (var place in Written(given.Expression, depth + 1))
                    yield return place;
        }

        // ---- What C# has that the simulation's code has no form of ----

        // Why a statement the lowering has no case for is refused, and what to write: PCS0100.
        string NoFormOf(StatementSyntax s)
        {
            switch (s)
            {
                case UnsafeStatementSyntax _:
                case FixedStatementSyntax _:
                    return "`unsafe` and `fixed` aren't supported in simulated code. Use arrays and indexes.";
            }
            return $"This statement ({s.Kind()}) isn't supported in simulated code. Use `if`, loops and methods.";
        }

        // Why an expression the lowering has no case for is refused, and what to write: PCS0102. Null where it was
        // refused already: `e = ref other;`, the `ref` local's declaration says so.
        string NoFormOf(ExpressionSyntax e)
        {
            switch (e)
            {
                case RefExpressionSyntax given when given.Parent is AssignmentExpressionSyntax a && Strip(a.Left) is IdentifierNameSyntax id
                    && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && local.IsRef:
                    return null;
                case RefExpressionSyntax _ when e.Parent is ReturnStatementSyntax || e.Parent is ArrowExpressionClauseSyntax:
                    return "Methods can't return by `ref` in simulated code. Return the value, or take a `ref` parameter and change it there.";
                case RefExpressionSyntax _:
                    return "`ref` can only be used for a local (`ref var e = ref items[i];`) or an argument in simulated code.";
                case AnonymousMethodExpressionSyntax _:
                    return "`delegate { ... }` isn't supported in simulated code. Use a lambda: `(a, b) => ...`.";
                // `new Trader { Worth = { ["sword"] = 30 } }`, which adds to what the field was made with
                case InitializerExpressionSyntax adds when adds.Parent is AssignmentExpressionSyntax into && into.Right == adds:
                    return $"`{into.Left} = {{ ... }}` with no `new` isn't supported in simulated code. Make a new one: `{into.Left} = new() {{ ... }}`.";
                case AnonymousObjectCreationExpressionSyntax _:
                    return "Anonymous types (`new { ... }`) aren't supported in simulated code. Declare a struct, or use a tuple: `(a: 1, b: 2)`.";
                // (A query a chain reads is the chain's: Lowerer.Linq.Query.cs)
                case QueryExpressionSyntax query:
                    return QueryAlone(query);
                case StackAllocArrayCreationExpressionSyntax _:
                case ImplicitStackAllocArrayCreationExpressionSyntax _:
                    return "`stackalloc` isn't supported in simulated code. Use an array: `new int[n]`.";
                // (Every other is read as the collection it makes: Lowerer.ReadAs.Listed.cs)
                case ExpressionSyntax _ when e.RawKind == CollectionExpression:
                    return ListedRefused(e);
                case WithExpressionSyntax with:
                    return $"`with` isn't supported in simulated code. Copy, then change: `var copy = {with.Expression}; copy.field = ...;`";
            }
            return $"This expression ({e.Kind()}) isn't supported in simulated code. Use locals, operators and method calls.";
        }

        // `sizeof` of a number type is a constant, the same everywhere: that number. Null for a struct's.
        string SizeOfConstant(SizeOfExpressionSyntax s) =>
            model.GetConstantValue(s) is { HasValue: true, Value: int size } ? size.ToString(System.Globalization.CultureInfo.InvariantCulture) : null;

        // ---- Text and numbers as C# writes them ----

        // Whether every escape in a C# text's written form is one Purr's text has (`\"`, `\\`, `\n`, `\r`, `\t`):
        // then it is written as it is, byte for byte. A control character typed into it, as a tab may be, isn't.
        static bool PurrEscapes(string written)
        {
            for (int i = 0; i < written.Length; i++)
            {
                if (written[i] < ' ' || written[i] == '\u007f')
                    return false;
                if (written[i] != '\\')
                    continue;
                if (i + 1 >= written.Length || "\"\\nrt".IndexOf(written[i + 1]) < 0)
                    return false;
                i++;
            }
            return true;
        }

        // C#'s text by its value, in Purr's escapes (`{{` stays as it is, as both interpolations write it); null
        // where it holds a control character Purr's text has none of (`\0`, `\a`, `\x01`).
        static string Escaped(string value)
        {
            var b = new StringBuilder();
            foreach (char c in value)
            {
                switch (c)
                {
                    case '\\': b.Append("\\\\"); break;
                    case '"': b.Append("\\\""); break;
                    case '\n': b.Append("\\n"); break;
                    case '\r': b.Append("\\r"); break;
                    case '\t': b.Append("\\t"); break;
                    default:
                        if (c < ' ' || c == '\u007f')
                            return null;
                        b.Append(c);
                        break;
                }
            }
            return b.ToString();
        }

        string ControlRefused(SyntaxNode at, string value)
        {
            char control = value.First(c => c < ' ' && c != '\n' && c != '\r' && c != '\t' || c == '\u007f');
            Report(at, "PCS0104", $"This text contains an unsupported control character (U+{(int)control:X4}). Remove it, or store it as a `char`: `(char){(int)control}`.");
            return "\"\"";
        }

        // A string literal: as it is written where its escapes are Purr's, else from its value (`@"C:\dir"`,
        // `"it\'s"`, `"\u00e9"`).
        string TextLiteral(LiteralExpressionSyntax literal)
        {
            string written = literal.Token.Text;
            if (written.StartsWith("\"", StringComparison.Ordinal) && !IsRawText(written) && PurrEscapes(written))
                return written;
            string value = (string)literal.Token.Value ?? "";
            return Escaped(value) is string text ? "\"" + text + "\"" : ControlRefused(literal, value);
        }

        // `"""Say "hi" twice"""`, over lines too: C# 11's text with nothing escaped in it, as Godot's C# writes it
        static bool IsRawText(string written) => written.TrimStart('$').StartsWith("\"\"\"", StringComparison.Ordinal);

        // A run of an interpolated string's text, `$"..."`, `$@"..."` (over lines too) or `$"""..."""`, the same way.
        // A brace in raw text is one (`$$"""{ {{score}} }"""`), where the others write it twice, as Purr does.
        string InterpolatedText(InterpolatedStringTextSyntax t, bool verbatim, bool raw)
        {
            string written = t.TextToken.Text;
            if (!verbatim && !raw && PurrEscapes(written))
                return written;
            string value = t.TextToken.ValueText;
            if (Escaped(value) is string text)
                return raw ? text.Replace("{", "{{").Replace("}", "}}") : text;
            ControlRefused(t, value);
            return "";
        }

        // A whole number as Purr writes it: the lowest int is `0x80000000` and the lowest long `0x8000000000000000`
        // (a hex number is read as its bits), where `-2147483648` would be the long 2147483648 made negative.
        static string WholeNumber(object value) => value switch
        {
            int i when i == int.MinValue => "0x80000000",
            long l when l == long.MinValue => "0x8000000000000000",
            _ => Convert.ToString(value, System.Globalization.CultureInfo.InvariantCulture),
        };
    }
}
