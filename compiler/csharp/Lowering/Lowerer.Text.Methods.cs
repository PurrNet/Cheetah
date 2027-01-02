// The methods of C#'s text that Purr's text has no name for: `string.Join`, `Remove`, `Equals`, a comparison that
// ignores case, a split by any of several characters, `text[1..3]`. Each is a function written into the game where one
// is used, or the line Purr has for it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string TextJoinCode =
            "// .NET's string.Join, of a list.\n" +
            "string TextJoin(string separator, List<string> parts)\n" +
            "{\n" +
            "    mut string text = \"\";\n" +
            "    for (int i = 0; i < parts.count; i++) text += i == 0 ? parts[i] : separator + parts[i];\n" +
            "    return text;\n" +
            "}\n";

        const string TextJoinOfCode =
            "// .NET's string.Join, of a list of what is no text: each as text shows it.\n" +
            "string TextJoinOf<T>(string separator, List<T> parts)\n" +
            "{\n" +
            "    mut string text = \"\";\n" +
            "    for (int i = 0; i < parts.count; i++) text += i == 0 ? $\"{parts[i]}\" : separator + $\"{parts[i]}\";\n" +
            "    return text;\n" +
            "}\n";

        const string TextRemoveCode =
            "string TextRemove(string text, int at, int count) { return text.Substring(0, at) + text.Substring(at + count); }\n";

        const string TextOfCode =
            "// `new string(characters)`\n" +
            "string TextOf(List<char> characters)\n" +
            "{\n" +
            "    mut string text = \"\";\n" +
            "    foreach (var c in characters) text += c;\n" +
            "    return text;\n" +
            "}\n";

        const string TextCharsCode =
            "// .NET's ToCharArray\n" +
            "List<char> TextChars(string text)\n" +
            "{\n" +
            "    mut List<char> characters = [];\n" +
            "    foreach (var c in text) characters.Add(c);\n" +
            "    return characters;\n" +
            "}\n";

        const string TextTrimmedCode =
            "// .NET's Trim, TrimStart and TrimEnd: none of `of` trims what Purr's Trim does.\n" +
            "bool TextTrims(List<char> of, char c) { return of.count == 0 ? c == ' ' || c == '\\t' || c == '\\n' || c == '\\r' : of.Contains(c); }\n" +
            "string TextTrimmed(string text, List<char> of, bool start, bool end)\n" +
            "{\n" +
            "    mut int from = 0;\n" +
            "    mut int to = text.length;\n" +
            "    while (start && from < to && TextTrims(of, text[from])) from++;\n" +
            "    while (end && to > from && TextTrims(of, text[to - 1])) to--;\n" +
            "    return text.Substring(from, to - from);\n" +
            "}\n";

        const string TextSplitCode =
            "// .NET's Split by any of several characters (none given: by spaces), and without the empty pieces.\n" +
            "List<string> TextSplit(string text, List<char> by, bool full)\n" +
            "{\n" +
            "    mut List<string> pieces = [];\n" +
            "    mut int from = 0;\n" +
            "    mut int i = 0;\n" +
            "    foreach (var c in text)\n" +
            "    {\n" +
            "        if (by.count == 0 ? c == ' ' || c == '\\t' || c == '\\n' || c == '\\r' : by.Contains(c))\n" +
            "        {\n" +
            "            if (!full || i > from) pieces.Add(text.Substring(from, i - from));\n" +
            "            from = i + 1;\n" +
            "        }\n" +
            "        i++;\n" +
            "    }\n" +
            "    if (!full || i > from) pieces.Add(text.Substring(from));\n" +
            "    return pieces;\n" +
            "}\n";

        // A character as the text of it alone.
        string CharText(ExpressionSyntax c) =>
            model.GetConstantValue(c) is { HasValue: true, Value: char known } && known >= ' ' ? Quote(known.ToString()) : "$\"{" + Expression(c) + "}\"";

        static bool IsChar(ITypeSymbol type) => type?.SpecialType == SpecialType.System_Char;

        // A method of text C# has and Purr writes otherwise. Null for one Purr has by its own name, and for any other.
        string TextCall(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            var args = call.ArgumentList.Arguments;
            string name = method.Name;
            string given(int i) => Expression(args[i].Expression);
            ITypeSymbol typeOf(int i) => model.GetTypeInfo(args[i].Expression).Type;
            // A character or a text, as text
            string text(int i) => IsChar(typeOf(i)) ? CharText(args[i].Expression) : given(i);

            if (method.IsStatic)
                switch (name)
                {
                    case "Join": return Joined(call, method, text(0), 1);
                    case "Concat": return Joined(call, method, "\"\"", 0);
                    case "Equals" when args.Count == 2: return "(" + Operand(given(0)) + " == " + Operand(given(1)) + ")";
                    case "Equals" when args.Count == 3: return Folded(args[2].Expression) is bool fold ? Alike(given(0), given(1), fold) : "default";
                    default: return null;
                }
            switch (name)
            {
                case "Equals" when args.Count == 1 && IsText(typeOf(0)): return "(" + Operand(target()) + " == " + Operand(given(0)) + ")";
                case "Equals" when args.Count == 2: return Folded(args[1].Expression) is bool same ? Alike(target(), given(0), same) : "default";
                // With how the two are compared
                case "Contains": case "StartsWith": case "EndsWith": case "IndexOf":
                    if (args.Count == 2 && method.Parameters[1].Type.Name == "StringComparison")
                    {
                        if (!(Folded(args[1].Expression) is bool fold))
                            return "default";
                        return fold ? Operand(target()) + ".ToUpper()." + name + "(" + Operand(text(0)) + ".ToUpper())" : target() + "." + name + "(" + given(0) + ")";
                    }
                    if (name == "IndexOf" && args.Count == 2)
                        return target() + ".IndexOf(" + text(0) + ", " + given(1) + ")";
                    return args.Count == 1 ? null : TextRefused(call, name);
                case "LastIndexOf" when args.Count > 1: return TextRefused(call, name);
                case "Remove" when args.Count == 1: return target() + ".Substring(0, " + given(0) + ")";
                case "Remove": return Use("TextRemove", TextRemoveCode) + "(" + target() + ", " + given(0) + ", " + given(1) + ")";
                case "ToCharArray" when args.Count == 0: return Use("TextChars", TextCharsCode) + "(" + target() + ")";
                case "Trim" or "TrimStart" or "TrimEnd" when args.Count == 0: return null;
                case "Trim": case "TrimStart": case "TrimEnd":
                    return Use("TextTrimmed", TextTrimmedCode) + "(" + target() + ", " + Characters(call, 0, args.Count) + ", " + (name != "TrimEnd" ? "true" : "false") + ", " + (name != "TrimStart" ? "true" : "false") + ")";
                case "Split": return Split(call, method, target);
                case "Replace" when args.Count > 2: return TextRefused(call, name);
                case "ToUpper" when args.Count > 0: case "ToLower" when args.Count > 0: return TextRefused(call, name);
            }
            return null;
        }

        string TextRefused(InvocationExpressionSyntax call, string name) =>
            Refused(call, $"This form of `string.{name}` has no simulated version. Cut the text first with `Substring`, or use fewer arguments.");

        // Whether a StringComparison ignores case: null, said, where it is no constant.
        bool? Folded(ExpressionSyntax how)
        {
            if (!(model.GetSymbolInfo(how).Symbol is IFieldSymbol kind && kind.ContainingType?.Name == "StringComparison"))
            {
                Refused(how, $"`{Short(how)}` must be a constant here, like `StringComparison.OrdinalIgnoreCase`.");
                return null;
            }
            CultureNamed(how, "StringComparison." + kind.Name);
            return kind.Name.EndsWith("IgnoreCase", StringComparison.Ordinal);
        }

        static string Alike(string a, string b, bool fold) =>
            fold ? "(" + Operand(a) + ".ToUpper() == " + Operand(b) + ".ToUpper())" : "(" + Operand(a) + " == " + Operand(b) + ")";

        // The characters a call is given from `from` to `to`: written one by one (a `params`), or an array of them.
        string Characters(InvocationExpressionSyntax call, int from, int to)
        {
            var given = call.ArgumentList.Arguments.Skip(from).Take(to - from).ToList();
            if (given.Count == 1 && model.GetTypeInfo(given[0].Expression).ConvertedType is IArrayTypeSymbol)
                return IsNull(given[0].Expression) ? "[]" : Expression(given[0].Expression);
            return "[" + string.Join(", ", given.Select(a => Expression(a.Expression))) + "]";
        }

        string Split(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            var args = call.ArgumentList.Arguments;
            int count = args.Count;
            bool full = false;
            if (count > 1 && model.GetTypeInfo(args[count - 1].Expression).Type?.Name == "StringSplitOptions")
            {
                var options = model.GetConstantValue(args[count - 1].Expression);
                if (!options.HasValue || !(options.Value is int kind) || kind > 1)
                    return Refused(args[count - 1], "`Split` takes `StringSplitOptions.None` or `RemoveEmptyEntries` in simulated code. Trim each piece in a loop.");
                full = kind == 1;
                count--;
                if (count > 1)
                    return Refused(call, "`Split` can't take a count in simulated code. Split it all and use the pieces you need.");
            }
            else if (count == 2 && method.Parameters.Length > 1 && method.Parameters[1].Type.SpecialType == SpecialType.System_Int32)
                return Refused(call, "`Split` can't take a count in simulated code. Split it all and use the pieces you need.");
            // By one text or one character: Purr's own
            if (count == 1 && !(model.GetTypeInfo(args[0].Expression).ConvertedType is IArrayTypeSymbol))
            {
                return target() + ".Split(" + Expression(args[0].Expression) + (full ? ", false)" : ")");
            }
            if (count == 1 && model.GetTypeInfo(args[0].Expression).ConvertedType is IArrayTypeSymbol by && IsText(by.ElementType))
                return Refused(call, "`Split` by several texts has no simulated version. Split by characters, or replace them with one first: `text.Replace(\"; \", \",\").Split(',')`.");
            return Use("TextSplit", TextSplitCode) + "(" + target() + ", " + Characters(call, 0, count) + ", " + (full ? "true" : "false") + ")";
        }

        // `string.Join(", ", names)` and `string.Concat(names)`: of a list, a chain, or the values written one by one.
        string Joined(InvocationExpressionSyntax call, IMethodSymbol method, string separator, int from)
        {
            var args = call.ArgumentList.Arguments;
            if (from == 1 && args.Count == 4 && method.Parameters.Length == 4 && method.Parameters[1].Type is IArrayTypeSymbol)
                return Refused(call, "`string.Join` can't take a part of an array in simulated code. Join a list of the ones you want.");
            var only = args.Count == from + 1 ? Strip(args[from].Expression) : null;
            var type = only == null ? null : model.GetTypeInfo(only).Type;
            if (only != null && !IsText(type) && type != null && (type is IArrayTypeSymbol || type.AllInterfaces.Concat(new[] { type }).Any(i => i.OriginalDefinition.SpecialType == SpecialType.System_Collections_Generic_IEnumerable_T)))
            {
                string items = JoinedItems(only, type, out var element);
                if (items == null)
                    return RefuseAt(only, "PCS0143", $"`{method.Name}` can't go through `{Short(only)}`, which is {Described(type)}. Put what you want to join in a `List<string>`.");
                // (What a list written in place is a list of, the helper can't tell by itself)
                string of = items.StartsWith("[", StringComparison.Ordinal) ? "<" + TypeName(element, only) + ">" : "";
                if (OwnToString(element, only) is IMethodSymbol says)
                {
                    if (ItsText(says, only) == ".ToString()")
                        return Use("TextJoinSaid", TextJoinSaidCode) + of + "(" + separator + ", " + items + ")";
                    cantSay[says] = new LoweringDiagnostic(only.GetLocation(), "PCS0143", $"`{method.Name}` can't go through `{Short(only)}`, because its values' `ToString` asks the match for something. Put what you want to join in a `List<string>`.");
                    return "default"; // (this lowering isn't the last)
                }
                if (SayCopies && IsBuilder(element))
                    return Use("TextJoinBuilders", TextJoinSaidCode.Replace("TextJoinSaid<T>", "TextJoinBuilders").Replace("List<T>", "List<StringBuilder>").Replace(".ToString()", BuilderText).Replace("what says itself", "StringBuilders")) + "(" + separator + ", " + items + ")";
                return IsText(element) ? Use("TextJoin", TextJoinCode) + "(" + separator + ", " + items + ")" : Use("TextJoinOf", TextJoinOfCode) + of + "(" + separator + ", " + items + ")";
            }
            string written(ArgumentSyntax a)
            {
                if (IsChar(model.GetTypeInfo(a.Expression).Type))
                    return CharText(a.Expression);
                if (MayBeNone(a.Expression))
                    return TextPart(a.Expression);
                string value = Expression(a.Expression);
                return IsText(model.GetTypeInfo(a.Expression).Type) ? value : !TextParts.Apart(value) ? "$\"{" + TextParts.Picked(value) + "}\"" : "\"\" + (" + value + ")";
            }
            return Use("TextJoin", TextJoinCode) + "(" + separator + ", [" + string.Join(", ", args.Skip(from).Select(written)) + "])";
        }

        // What a join goes through, as a list: null where it is nothing the simulation has a list of.
        string JoinedItems(ExpressionSyntax from, ITypeSymbol type, out ITypeSymbol element)
        {
            element = ElementOf(type);
            if (ChainOf(from, model) is LinqChain chain)
            {
                element = (type.AllInterfaces.Concat(new[] { type }).First(i => i.OriginalDefinition.SpecialType == SpecialType.System_Collections_Generic_IEnumerable_T) as INamedTypeSymbol)?.TypeArguments[0] ?? element;
                // Taken whole, as a `ToList()` at its end would have it, in a loop before the line
                return chain.End == null ? ChainAhead(chain, from) : Expression(from);
            }
            // (an array kept at its length is no list in Purr: a list of its elements)
            if (type is IArrayTypeSymbol { Rank: 1 } && IsFixedArray(from))
                return Attribute(model.GetSymbolInfo(from).Symbol, "Length").ConstructorArguments[0].Value is int n && n > 0 && n <= ArrayWritten && !RepeatsWork(from) && Expression(from) is string array
                    ? "[" + string.Join(", ", Enumerable.Range(0, n).Select(i => array + "[" + i + "]")) + "]" : null;
            if (type is IArrayTypeSymbol { Rank: 1 } || IsCollection(type, "List"))
                return Expression(from);
            if (IsCollection(type, "HashSet"))
                return SetList(from);
            if (IsQueue(type))
                return Use("QueueItems", QueueItemsCode) + "(" + Expression(from) + ")";
            if (IsStack(type))
                return Use("StackItems", StackItemsCode) + "(" + Expression(from) + ")";
            if (from is MemberAccessExpressionSyntax view && model.GetSymbolInfo(view).Symbol is IPropertySymbol part && IsCollection(part.ContainingType, "Dictionary"))
            {
                element = ((INamedTypeSymbol)part.ContainingType).TypeArguments[part.Name == "Keys" ? 0 : 1];
                return (part.Name == "Keys" ? Use("MapKeys", MapKeysCode) : Use("MapValues", MapValuesCode)) + "(" + Expression(view.Expression) + ")";
            }
            return null;
        }

        // `new string('-', 5)`, `new string(characters)`.
        string TextCreation(BaseObjectCreationExpressionSyntax creation, SeparatedSyntaxList<ArgumentSyntax> args)
        {
            if (args.Count == 2 && IsChar(model.GetTypeInfo(args[0].Expression).Type))
                return CharText(args[0].Expression) + ".Repeat(" + Expression(args[1].Expression) + ")";
            if (args.Count == 1 && model.GetTypeInfo(args[0].Expression).Type is IArrayTypeSymbol)
                return Use("TextOf", TextOfCode) + "(" + Expression(args[0].Expression) + ")";
            return RefuseAt(creation, "PCS0109", "This text can't be made here. Use `new string('-', 5)`, `new string(characters)` or `text.Substring(start, length)`.");
        }

        // `text[1..3]`, `text[..^1]`, `costs[2..]`: a piece of a text, or a new array of an array's elements. Null where
        // the index is no range.
        string Ranged(ElementAccessExpressionSyntax el)
        {
            if (el.ArgumentList.Arguments.Count != 1 || !(Strip(el.ArgumentList.Arguments[0].Expression) is RangeExpressionSyntax range))
                return null;
            var type = model.GetTypeInfo(el.Expression).Type;
            bool ofText = IsText(type);
            if (!ofText && !(type is IArrayTypeSymbol { Rank: 1 }))
                return null;
            bool fromEnd(ExpressionSyntax e) => e != null && Strip(e).IsKind(SyntaxKind.IndexExpression);
            // Each is written more than once: what it is measured on, and where it starts
            if ((fromEnd(range.LeftOperand) || range.RightOperand == null && !ofText || fromEnd(range.RightOperand)) && !Calm(el.Expression))
                return RefuseAt(el.Expression, "PCS0551", $"Store `{Short(el.Expression)}` in a local before taking a range of it.");
            if (range.LeftOperand != null && !Calm(range.LeftOperand))
                return RefuseAt(range.LeftOperand, "PCS0551", $"Store `{Short(range.LeftOperand)}` in a local before using it in a range.");
            string on = Expression(el.Expression);
            string place(ExpressionSyntax e) => fromEnd(e)
                ? on + (ofText ? ".length" : ".count") + " - " + Operand(((PrefixUnaryExpressionSyntax)Strip(e)).Operand)
                : Expression(e);
            string start = range.LeftOperand == null ? "0" : place(range.LeftOperand);
            if (ofText && range.RightOperand == null)
                return on + ".Substring(" + start + ")";
            string end = range.RightOperand == null ? on + ".count" : place(range.RightOperand);
            string length = start == "0" ? end : end + " - " + Operand(start);
            return ofText ? on + ".Substring(" + start + ", " + length + ")" : Use("ListRange", ListRangeCode) + "(" + on + ", " + start + ", " + length + ")";
        }
    }
}
