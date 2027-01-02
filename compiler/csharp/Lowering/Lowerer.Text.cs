// Text the simulation keeps or compares: `string.Format` with a format it can read, `ToString("F1")`, the format of
// an interpolation's value, and a StringBuilder, which is text that grows (`sb.Append(a).AppendLine(b);` is one
// `+=` of an interpolated string). The simulation's text is the same characters on every machine: a number's format
// is written as Unity writes it with the invariant culture (Lowerer.Text.Formats.cs), and one that is this machine's
// country's (`C`, a CultureInfo) is refused with what to write. Text only a shown line uses stays plain C#, with all
// of .NET (Lowerer.Identity.Shown.cs).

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
        static bool IsBuilder(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.Name == "StringBuilder" && named.ContainingNamespace?.ToDisplayString() == "System.Text";

        static bool IsWhole(ITypeSymbol type) =>
            type != null && (type.SpecialType == SpecialType.System_Int32 || type.SpecialType == SpecialType.System_Int64 || type.SpecialType == SpecialType.System_Byte);

        static bool IsFraction(ITypeSymbol type) =>
            type != null && (type.SpecialType == SpecialType.System_Single || type.SpecialType == SpecialType.System_Double);

        // Text being put together: what is written as it is, and values. It is an interpolated string, or, where a
        // value's code has a `"` in it (`ready ? "yes" : "no"`), which an interpolation's braces can't hold, its
        // pieces joined with `+` from a text on.
        sealed class TextParts
        {
            // One string for what is written (as it stands between quotes), two for a value: its code and its format
            readonly List<string[]> pieces = new List<string[]>();
            public int Values;
            public string Only;         // The one value it is, where it is a value of text alone
            public bool Unheld;         // A value with a format has a `"` in its code: neither form holds it
            bool quoted;

            public void Literal(string written)
            {
                Only = null;
                var text = new StringBuilder();
                foreach (char c in written)
                {
                    switch (c)
                    {
                        case '\\': text.Append("\\\\"); break;
                        case '"': text.Append("\\\""); break;
                        case '\n': text.Append("\\n"); break;
                        case '\r': text.Append("\\r"); break;
                        case '\t': text.Append("\\t"); break;
                        default: text.Append(c); break;
                    }
                }
                if (pieces.Count > 0 && pieces[pieces.Count - 1].Length == 1)
                    pieces[pieces.Count - 1][0] += text;
                else
                    pieces.Add(new[] { text.ToString() });
            }

            public void Value(string code, string format, bool isText)
            {
                Only = pieces.Count == 0 && format == null && isText ? code : null;
                Values++;
                // (`kind switch { ... }` has braces of its own, and `a ? b : c` a ':' that would start a format)
                bool apart = Apart(code);
                quoted |= apart;
                Unheld |= apart && format != null;
                if (!apart)
                    code = Picked(code);
                pieces.Add(new[] { code, format });
            }

            /// <summary>Whether an interpolation's braces can't hold the code of a value.</summary>
            public static bool Apart(string code) => code.IndexOf('"') >= 0 || code.IndexOf('{') >= 0;

            /// <summary>...and one they can as they take it: `a ? b : c` in parentheses.</summary>
            public static string Picked(string code) => code.IndexOf('?') >= 0 ? "(" + code + ")" : code;

            public bool Empty => pieces.Count == 0;

            public override string ToString()
            {
                if (Only != null)
                    return Only;
                if (Values == 0)
                    return "\"" + string.Concat(pieces.Select(p => p[0])) + "\"";
                if (!quoted)
                    return "$\"" + string.Concat(pieces.Select(p => p.Length == 1 ? p[0].Replace("{", "{{").Replace("}", "}}") : "{" + p[0] + (p[1] == null ? "" : ":" + p[1]) + "}")) + "\"";
                // Text joins with anything, from a text on
                var joined = new List<string>();
                if (pieces[0].Length != 1)
                    joined.Add("\"\"");
                foreach (var p in pieces)
                    joined.Add(p.Length == 1 ? "\"" + p[0] + "\"" : p[1] == null ? "(" + p[0] + ")" : "$\"{" + p[0] + ":" + p[1] + "}\"");
                return "(" + string.Join(" + ", joined) + ")";
            }
        }

        string Unheld(SyntaxNode at) =>
            RefuseAt(at, "PCS0552", "The text in this value's format contains a quote, which isn't supported here. Store the formatted value in a local first.");

        // A value's place in text: a constant text or character as it reads, anything else as a value.
        void TextValue(TextParts parts, ExpressionSyntax value, string format)
        {
            var constant = model.GetConstantValue(value);
            if (format == null && constant.HasValue && (constant.Value is string || constant.Value is char))
            {
                parts.Literal(constant.Value.ToString());
                return;
            }
            if (MayBeNone(value))
                parts.Value(TextPart(value, "", format), null, true);
            else
                parts.Value(Expression(value), format, model.GetTypeInfo(value).Type?.SpecialType == SpecialType.System_String);
        }

        // A C# format as the simulation's text has it, for a value of `type` or one that may be none; null where it has none
        // (said at `at`): Lowerer.Text.Formats.cs
        string TextFormat(string format, ITypeSymbol type, SyntaxNode at) => NumberFormat(format, IsNullable(type) ? ((INamedTypeSymbol)type).TypeArguments[0] : type, at);

        // `string.Format("{0} of {1:F1}", a, b)`, `sb.AppendFormat(...)`: the format's text with each value in its
        // place. False where it is refused.
        bool Formatted(TextParts parts, InvocationExpressionSyntax call, int formatAt)
        {
            var args = call.ArgumentList.Arguments;
            var format = model.GetConstantValue(args[formatAt].Expression);
            if (!format.HasValue || !(format.Value is string text))
            {
                RefuseAt(args[formatAt].Expression, "PCS0552", "The format string must be a constant here. Use `$\"...\"` with the values in it.");
                return false;
            }
            var values = args.Skip(formatAt + 1).Select(a => a.Expression).ToList();
            if (values.Count == 1 && model.GetTypeInfo(values[0]).Type is IArrayTypeSymbol)
            {
                RefuseAt(values[0], "PCS0552", "Pass the format's values one by one, not as an array.");
                return false;
            }
            var used = new HashSet<int>();
            for (int i = 0; i < text.Length; i++)
            {
                char c = text[i];
                if ((c == '{' || c == '}') && i + 1 < text.Length && text[i + 1] == c)
                {
                    parts.Literal(c.ToString());
                    i++;
                    continue;
                }
                if (c != '{')
                {
                    parts.Literal(c.ToString());
                    continue;
                }
                int close = text.IndexOf('}', i);
                string hole = close < 0 ? "" : text.Substring(i + 1, close - i - 1);
                int colon = hole.IndexOf(':'), comma = hole.IndexOf(',');
                string number = hole.Substring(0, comma >= 0 && (colon < 0 || comma < colon) ? comma : colon >= 0 ? colon : hole.Length).Trim();
                if (close < 0 || !int.TryParse(number, out int index) || index < 0 || index >= values.Count)
                {
                    RefuseAt(args[formatAt].Expression, "PCS0552", $"This format uses `{{{hole}}}`, but only {values.Count} value{(values.Count == 1 ? " is" : "s are")} passed. Placeholders start at `{{0}}`.");
                    return false;
                }
                if (comma >= 0 && (colon < 0 || comma < colon))
                {
                    RefuseAt(args[formatAt].Expression, "PCS0147", "Alignment in formats (`{0,8}`) isn't supported in simulated code. Pad the text yourself.");
                    return false;
                }
                var value = values[index];
                // A value written twice is worked out twice: one that is the same each time
                if (!used.Add(index) && !Calm(value))
                {
                    RefuseAt(value, "PCS0552", $"`{Short(value)}` is used twice in this format. Store it in a local first.");
                    return false;
                }
                string given = colon >= 0 ? hole.Substring(colon + 1) : null;
                string format1 = given == null ? null : TextFormat(given, model.GetTypeInfo(value).Type, args[formatAt].Expression);
                if (given != null && format1 == null)
                    return false;
                TextValue(parts, value, string.IsNullOrEmpty(format1) ? null : format1);
                i = close;
            }
            return true;
        }

        // `x.ToString("F1")`, `x.ToString(CultureInfo.InvariantCulture)`: null where the call is no such one.
        string FormattedNumber(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            var args = call.ArgumentList.Arguments;
            if (method.Name != "ToString" || args.Count == 0 || args.Count > 2 || !(call.Expression is MemberAccessExpressionSyntax on))
                return null;
            var type = model.GetTypeInfo(on.Expression).Type;
            if (!IsWhole(type) && !IsFraction(type))
                return null;
            string format = null;
            foreach (var arg in args)
            {
                var given = model.GetTypeInfo(arg.Expression).Type;
                if (given?.SpecialType == SpecialType.System_String)
                {
                    var constant = model.GetConstantValue(arg.Expression);
                    if (!constant.HasValue)
                        return RefuseAt(arg.Expression, "PCS0552", "The format must be a constant here: `ToString(\"F1\")`.");
                    format = TextFormat((string)constant.Value, type, arg.Expression);
                    if (format == null && !string.IsNullOrEmpty((string)constant.Value))
                        return "\"\"";
                }
                else if (!(model.GetSymbolInfo(arg.Expression).Symbol is IPropertySymbol culture && culture.Name == "InvariantCulture"))
                {
                    return RefuseAt(arg.Expression, "PCS0552", $"`{Short(arg.Expression)}` can't be used in simulated code, because it depends on the machine's language. Remove it, or pass `CultureInfo.InvariantCulture`.");
                }
            }
            return "$\"{" + target() + (string.IsNullOrEmpty(format) ? "" : ":" + format) + "}\"";
        }

        // ---- StringBuilder: text that grows ----

        // One is an object where the match has those: two names of it are one text (Lowerer.Sharing.cs). Its text, after its place
        string BuilderText => SayCopies ? ".text" : "";

        string BuilderType() => Use("StringBuilder", "// .NET's StringBuilder: text that grows\nstruct StringBuilder\n{\n    string text;\n}\n");

        // Whether `e` is one that is written where text goes, `$"{sb}"` or `sb.Append(other)`, which reads what is in it
        bool BuilderRead(ExpressionSyntax e)
        {
            if (!SayCopies || Strip(e) != e || !IsBuilder(model.GetTypeInfo(e).Type))
                return false;
            var whole = e;
            while (whole.Parent is ParenthesizedExpressionSyntax held)
                whole = held;
            if (whole.Parent is InterpolationSyntax)
                return true;
            if (whole.Parent is BinaryExpressionSyntax || whole.Parent is AssignmentExpressionSyntax { RawKind: (int)SyntaxKind.AddAssignmentExpression })
                return model.GetTypeInfo(whole.Parent).Type is ITypeSymbol sum && IsText(sum);
            return whole.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } && MakesText(model.GetSymbolInfo(call).Symbol as IMethodSymbol);
        }

        // The text of the StringBuilder `root`, for a line that changes it: one that no place names, `queue.Peek()`, or whose place may be
        // another the second time it's written, gets a name on the line before. Null where it can have none
        string BuilderNamed(ExpressionSyntax root, bool again)
        {
            if (ahead == null || !NeedsName(root) || IsPlace(root) && !again)
                return IsPlace(root) ? Expression(root) + BuilderText : null;
            string name = FormLocal(Strip(root), "whose");
            ahead.Add("mut var " + name + " = " + Expression(root) + ";");
            return name + BuilderText;
        }

        // `sb.Append(a).Append(b).AppendLine();` as one line, `sb += $"{a}{b}\n";`. Null for any other statement.
        string BuilderLine(ExpressionSyntax e)
        {
            if (!(Strip(e) is InvocationExpressionSyntax last) || !(model.GetSymbolInfo(last).Symbol is IMethodSymbol ends) || !IsBuilder(ends.ContainingType))
                return null;
            var calls = new List<InvocationExpressionSyntax>();
            ExpressionSyntax at = last;
            while (Strip(at) is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsBuilder(method.ContainingType))
            {
                calls.Insert(0, call);
                Came(call);
                at = on.Expression;
            }
            var root = Strip(at);
            string name = BuilderNamed(root, calls.Count > 1);
            if (name == null)
                return RefuseAt(root, "PCS0552", "Store the StringBuilder in a local or a field first: `var sb = new StringBuilder();`.") + ";";
            var parts = new TextParts();
            bool cleared = false, runs = false;
            // (`sb.Append(Next())`, where Next adds to it too: its own goes in first)
            string grown(SyntaxNode at)
            {
                string text = parts.Empty ? "\"\"" : parts.ToString();
                if (runs && ahead != null && !cleared)
                {
                    string added = FormLocal(at, "added");
                    ahead.Add("string " + added + " = " + text + ";");
                    text = added;
                }
                return name + (cleared ? " = " : " += ") + text + ";";
            }
            foreach (var call in calls)
            {
                var method = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
                var args = call.ArgumentList.Arguments;
                // (`sb.Append(a).Append(sb.Length)`: what is added so far is in it by then)
                if ((cleared || !parts.Empty) && args.Any(a => SeesBuilder(a.Expression)))
                {
                    if (ahead == null)
                        return BuilderCall(call, method, null) + ";";
                    if (parts.Unheld)
                        return Unheld(last) + ";";
                    ahead.Add(grown(call));
                    parts = new TextParts();
                    cleared = runs = false;
                }
                runs |= args.Any(a => RunsCode(a.Expression));
                switch (method.Name)
                {
                    case "Append" when args.Count == 1:
                        TextValue(parts, args[0].Expression, null);
                        break;
                    case "AppendLine" when args.Count <= 1:
                        if (args.Count == 1)
                            TextValue(parts, args[0].Expression, null);
                        // One character on every machine, where .NET's is this machine's (two on Windows)
                        parts.Literal("\n");
                        break;
                    case "AppendFormat" when args.Count >= 1 && model.GetTypeInfo(args[0].Expression).Type?.SpecialType == SpecialType.System_String:
                        if (!Formatted(parts, call, 0))
                            return "_ = 0;";
                        break;
                    case "Clear" when call == calls[0]:
                        cleared = true;
                        break;
                    default:
                        return RefuseAt(call, "PCS0552", $"`StringBuilder.{method.Name}`{(method.Name.StartsWith("Append", StringComparison.Ordinal) ? " with these arguments" : "")} isn't supported in simulated code. Use Append, AppendLine, AppendFormat or Clear, or build the text with `$\"...\"`.") + ";";
                }
            }
            if (parts.Unheld)
                return Unheld(last) + ";";
            return grown(last.Expression);
        }

        // Whether working out `e` can look at a StringBuilder: it names one, or runs code of the game's
        bool SeesBuilder(ExpressionSyntax e) => RunsCode(e) || e.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(part => IsBuilder(model.GetTypeInfo(part).Type));

        // ...which could add to one: not a static method that is handed numbers and text alone
        bool RunsCode(ExpressionSyntax e) => e.DescendantNodesAndSelf().OfType<ExpressionSyntax>().Any(part => model.GetSymbolInfo(part).Symbol is ISymbol named && named.DeclaringSyntaxReferences.Length > 0
            && (named is IPropertySymbol property && !IsAutoProperty(property)
                || named is IMethodSymbol method && !(method.IsStatic && method.Parameters.All(p => p.Type.TypeKind == TypeKind.Enum || p.Type.SpecialType != SpecialType.None && p.Type.SpecialType != SpecialType.System_Object))));

        // `sb[i] = 'x';`: one letter of the text, by its place, so that a value that adds to it is in. Null for any other statement.
        string BuilderLetter(ExpressionSyntax e)
        {
            if (!(Strip(e) is AssignmentExpressionSyntax { RawKind: (int)SyntaxKind.SimpleAssignmentExpression } set) || !(Strip(set.Left) is ElementAccessExpressionSyntax { ArgumentList: { Arguments: { Count: 1 } } } el)
                || !IsBuilder(model.GetTypeInfo(el.Expression).Type))
                return null;
            var at = Strip(el.ArgumentList.Arguments[0].Expression);
            bool end = at.IsKind(SyntaxKind.IndexExpression);
            string text = BuilderNamed(el.Expression, end);
            if (text == null || end && !SayCopies && !Calm(el.Expression))
                return RefuseAt(el, "PCS0551", $"Store `{Short(el.Expression)}` in a local before setting a letter of it.") + ";";
            return Use("TextSetAt", TextSetAtCode) + "(" + text + ", " + (end ? CountedBack(text + ".length", ((PrefixUnaryExpressionSyntax)at).Operand) : Expression(at)) + ", " + Expression(set.Right) + ");";
        }

        const string TextSetAtCode =
            "void TextSetAt(mut string text, int at, char letter) { text = $\"{text.Substring(0, at)}{letter}{text.Substring(at + 1)}\"; }\n";

        // `sb.Length -= 2;`, `sb.Length = 0;`, `sb.Length--;`: the text cut to that many characters. Null for any other statement.
        string BuilderCut(ExpressionSyntax e)
        {
            var (left, right, op) = Strip(e) switch
            {
                AssignmentExpressionSyntax a => (a.Left, a.Right, a.OperatorToken.ValueText.TrimEnd('=')),
                PostfixUnaryExpressionSyntax p => (p.Operand, null, p.OperatorToken.ValueText.Substring(0, 1)),
                PrefixUnaryExpressionSyntax p when p.IsKind(SyntaxKind.PreDecrementExpression) || p.IsKind(SyntaxKind.PreIncrementExpression) => (p.Operand, null, p.OperatorToken.ValueText.Substring(0, 1)),
                _ => (null, null, ""),
            };
            if (left == null || !(Strip(left) is MemberAccessExpressionSyntax length) || length.Name.Identifier.ValueText != "Length" || !IsBuilder(model.GetTypeInfo(length.Expression).Type))
                return null;
            string text = BuilderNamed(length.Expression, true), to = right == null ? "1" : Expression(right);
            if (text == null)
                return RefuseAt(length, "PCS0552", "Store the StringBuilder in a local or a field first: `var sb = new StringBuilder();`.") + ";";
            if (op.Length > 0)
                to = text + ".length " + op + " " + (right == null || right is LiteralExpressionSyntax ? to : "(" + to + ")");
            return to == "0" ? text + " = \"\";" : text + " = " + text + ".Substring(0, " + to + ");";
        }

        // A StringBuilder's call where a value is read.
        string BuilderCall(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            if (method.Name == "ToString" && call.ArgumentList.Arguments.Count == 0)
                return target() + BuilderText;
            return RefuseAt(call, "PCS0552", method.Name.StartsWith("Append", StringComparison.Ordinal) || method.Name == "Clear"
                ? $"`{method.Name}` must be its own statement: `sb.{method.Name}(...);`. Read the text on another line with `sb.ToString()`."
                : $"`StringBuilder.{method.Name}` isn't supported in simulated code. Use Append, AppendLine, AppendFormat, Clear, Length and ToString, or build the text with `$\"...\"`.");
        }
    }
}
