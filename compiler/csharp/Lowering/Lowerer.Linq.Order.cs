// Text in order: `a.CompareTo(b)`, `string.Compare(a, b)`, `string.CompareOrdinal(a, b)`, a sort's comparison of
// two texts, `OrderBy` and `ThenBy` by a text, `Min` and `Max` of text, a list of text sorted. Purr's text has no `<`:
// its `a.CompareTo(b)` (purrc's built-in, purr_str_compare) is under 0, 0 or over 0 by the texts' bytes as UTF-8
// keeps them, code point by code point, then their lengths. That is ordinal, the same on every machine, where .NET's
// `CompareTo` and `OrderBy` of text follow the machine's language: the order a simulation keeps can't. Ignoring
// case is ASCII's, as Purr's `ToUpper` is.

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
        static bool IsText(ITypeSymbol type) => type?.SpecialType == SpecialType.System_String;

        // `left` before `right` (after it, `down`; or the same, `orSame`), as Purr writes it for what both are:
        // numbers with `<`, text with its CompareTo.
        static string Precedes(string left, string right, ITypeSymbol type, bool down = false, bool orSame = false)
        {
            string op = (down ? " >" : " <") + (orSame ? "= " : " ");
            return IsText(type) ? Operand(left) + ".CompareTo(" + right + ")" + op + "0" : left + op + right;
        }

        // What a method is called on, as one operand: `(a + b).CompareTo(c)`.
        static string Operand(string text) => Top(text) ? text : "(" + text + ")";

        // `a.CompareTo(b)`, `string.Compare(...)` and `string.CompareOrdinal(...)` of text: Purr's CompareTo, or
        // refused with what to write. Null where the call is none of them.
        string TextOrder(InvocationExpressionSyntax call, IMethodSymbol method, Func<string> target)
        {
            var args = call.ArgumentList.Arguments;
            string name = method.Name;
            if (!method.IsStatic && name == "CompareTo")
            {
                if (args.Count != 1 || !IsText(model.GetTypeInfo(args[0].Expression).Type))
                    return Refused(call, "`CompareTo` on a string needs a string argument: `a.CompareTo(b)`.");
                return Operand(target()) + ".CompareTo(" + Expression(args[0].Expression) + ")";
            }
            if (!method.IsStatic || name != "Compare" && name != "CompareOrdinal")
                return null;
            if (args.Count == 2 && method.Parameters.All(p => IsText(p.Type)))
                return Compared(args[0].Expression, args[1].Expression, false);
            if (args.Count == 3 && name == "Compare" && IsText(method.Parameters[0].Type) && IsText(method.Parameters[1].Type))
            {
                var how = args[2].Expression;
                var constant = model.GetConstantValue(how);
                if (method.Parameters[2].Type.SpecialType == SpecialType.System_Boolean && constant.HasValue && constant.Value is bool ignore)
                    return Compared(args[0].Expression, args[1].Expression, ignore);
                if (method.Parameters[2].Type.Name == "StringComparison" && model.GetSymbolInfo(how).Symbol is IFieldSymbol kind && kind.ContainingType?.Name == "StringComparison")
                {
                    CultureNamed(how, "StringComparison." + kind.Name);
                    return Compared(args[0].Expression, args[1].Expression, kind.Name.EndsWith("IgnoreCase", StringComparison.Ordinal));
                }
                return Refused(how, $"`{Short(how)}` must be a constant here. Write both calls: `ignore ? string.Compare(a, b, true) : string.Compare(a, b)`.");
            }
            if (args.Count == 5)
                return Refused(call, $"`string.{name}` can't compare parts of text in simulated code. Use `a.Substring(indexA, length).CompareTo(b.Substring(indexB, length))`.");
            return Refused(call, $"`string.{name}` can't take a culture or options in simulated code. Use `string.Compare(a, b)` or `string.Compare(a, b, StringComparison.OrdinalIgnoreCase)`.");
        }

        // `a.CompareTo(b)`, or of both in capitals where case is ignored: .NET's OrdinalIgnoreCase compares them as its
        // invariant capitals, and Purr's `ToUpper` makes ASCII's.
        string Compared(ExpressionSyntax a, ExpressionSyntax b, bool ignoreCase)
        {
            string left = Expression(a), right = Expression(b);
            return ignoreCase
                ? Operand(left) + ".ToUpper().CompareTo(" + Operand(right) + ".ToUpper())"
                : Operand(left) + ".CompareTo(" + right + ")";
        }

        // A sort's key lambda (`OrderBy`, `ThenBy` and their `Descending`, `MinBy`, `MaxBy`), the one before a comparer
        // of text too, and before `Comparer<T>.Default` (Linq.Compare); or, for any other step, its one lambda.
        LambdaExpressionSyntax SortLambda(InvocationExpressionSyntax step) =>
            LambdaOf(step) ?? (step.ArgumentList.Arguments.Count == 2 && (TextComparer(step.ArgumentList.Arguments[1].Expression, model) != null || DefaultComparer(step.ArgumentList.Arguments[1].Expression, model))
                ? Strip(step.ArgumentList.Arguments[0].Expression) as LambdaExpressionSyntax : null);

        // A sort's key as it is compared: in capitals where its comparer ignores case (ASCII's letters). (A query's
        // `orderby` takes no comparer.)
        string Keyed(SyntaxNode step, string key)
        {
            if (!(step is InvocationExpressionSyntax call) || call.ArgumentList.Arguments.Count != 2 || !(TextComparer(call.ArgumentList.Arguments[1].Expression, model) is string comparer))
                return key;
            CultureNamed(call.ArgumentList.Arguments[1], "StringComparer." + comparer);
            return comparer.EndsWith("IgnoreCase", StringComparison.Ordinal) ? Operand(key) + ".ToUpper()" : key;
        }

        // A comparison that names a culture's order (`StringComparison.CurrentCulture`, `StringComparer.InvariantCulture`)
        // is the simulation's ordinal one all the same: the one place the code says one order and gets another, which a
        // hint says there, once a call (PCS0941). A plain sort of text says nothing: unity/dev.purrnet.cheetah/Documentation~/linq.md says it of all.
        void CultureNamed(SyntaxNode at, string named)
        {
            if (named.IndexOf("Culture", StringComparison.Ordinal) < 0)
                return;
            bool ignore = named.EndsWith("IgnoreCase", StringComparison.Ordinal);
            string ordinal = named.Substring(0, named.IndexOf('.') + 1) + (ignore ? "OrdinalIgnoreCase" : "Ordinal");
            Report(at, "PCS0941", $"`{named}` follows language rules in C#, but simulated code compares text by character code, so capitals come first. Use `{ordinal}` to make that clear.");
        }

        // Whether the simulation orders a sort's key: numbers, enums, chars and text. Said where it doesn't.
        bool SortKey(SyntaxNode step, ITypeSymbol key)
        {
            if (Ordered(key) || IsText(key))
                return true;
            string shown = key?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) ?? "of no type known here";
            string name = StepName(step, model);
            bool by = name is "MinBy" or "MaxBy";
            RefuseAt(step, "PCS0550", $"`{name}` can't {(by ? "compare" : "sort")} by a {shown}. Use a number, an enum or text: "
                    + (key?.SpecialType == SpecialType.System_Boolean ? $"`{name}(x => x.done ? 1 : 0)`." : $"`{name}(x => x.hp)`."));
            return false;
        }

        // `Min` and `Max` of text: the first that comes before (after) every other, ordinally, and "" of none (where
        // .NET's gives null): a flag beside it, as no text comes after every other.
        void TextExtreme(bool greatest, string value, string into, List<string> before, List<string> lines, SyntaxNode at)
        {
            string taken = ChainName(into + "Taken", at);
            before.Add("mut bool " + taken + " = false;");
            before.Add("mut string " + into + " = \"\";");
            if (!Simple(value))
            {
                string candidate = ChainName("candidate", at);
                lines.Add("    var " + candidate + " = " + value + ";");
                value = candidate;
            }
            lines.Add("    if (!" + taken + " || " + Precedes(value, into, model.Compilation.GetSpecialType(SpecialType.System_String), down: greatest) + ")");
            lines.Add("    {");
            lines.Add("        " + taken + " = true;");
            lines.Add("        " + into + " = " + value + ";");
            lines.Add("    }");
        }

        // `OrderBy(x => x.name, StringComparer.Ordinal)`: the comparer .NET gives text, by its name. Ordinal ones and
        // the culture's alike are the simulation's ordinal order; the ones that ignore case compare the keys in
        // capitals (ASCII's). Null where `e` is none of them.
        static string TextComparer(ExpressionSyntax e, CachedModel m) =>
            m.GetSymbolInfo(Strip(e)).Symbol is IPropertySymbol p && p.IsStatic && p.ContainingType?.Name == "StringComparer"
            && p.ContainingType.ContainingNamespace?.ToDisplayString() == "System"
            && p.Name is "Ordinal" or "OrdinalIgnoreCase" or "InvariantCulture" or "InvariantCultureIgnoreCase" or "CurrentCulture" or "CurrentCultureIgnoreCase"
                ? p.Name : null;
    }
}
