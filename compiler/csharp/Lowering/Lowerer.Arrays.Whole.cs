// .NET's own for a whole array or a part of one, written as the loop each is: `Array.Clear`, `Array.Fill`,
// `Array.Reverse` and `Array.Copy` (`Array.Sort` is in Lowerer.Linq.Compare.cs), of an array that is a list here and of
// one kept at its length. Past an array's end .NET throws, and the simulation reads zero and writes nothing.
// `Enum.GetValues(typeof(Kind))` is here too: an array of each value.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsWholeArrayCall(IMethodSymbol method) =>
            method != null && method.IsStatic && method.ContainingType?.SpecialType == SpecialType.System_Array && method.Name is "Clear" or "Fill" or "Reverse" or "Copy";

        // Which argument of one the call changes
        static int WholeArrayChanged(IMethodSymbol method, int given) => method.Name != "Copy" ? 0 : given == 5 ? 2 : 1;

        // False for any other statement.
        bool WholeArrayStatement(ExpressionSyntax e, int depth)
        {
            if (!(Strip(e) is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsWholeArrayCall(method))
                return false;
            var args = call.ArgumentList.Arguments.Select(a => a.Expression).ToList();
            string name = method.Name;
            var array = args[WholeArrayChanged(method, args.Count)];
            // (One made on the line, or in an element of a list, is said by PCS0015: CollectionArguments)
            if (!SayCopies && (!IsPlace(array) || Strip(array) is ElementAccessExpressionSyntax))
                return true;
            foreach (var place in name == "Copy" ? new[] { args[0], array } : new[] { array })
            {
                if (NeedsName(place))
                    return Named(place, line => Line(depth, line), () => WholeArrayStatement(e, depth));
                if (HasName(place))
                    continue;
                RefuseAt(place, "PCS0551", $"Store `{Short(place)}` in a local before `Array.{name}`.");
                return true;
            }
            var element = ElementOf(model.GetTypeInfo(array).Type);
            if (element == null)
                return false;
            // One object in two places is two here
            if (!SayCopies && name is "Fill" or "Copy" && (IsShared(element) || IsDataClass(element as INamedTypeSymbol)))
            {
                RefuseAt(call, "PCS0551", $"`Array.{name}` would put the same `{element.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` in two places, and each place has its own in simulated code. Use a loop that makes one for each element.");
                return true;
            }
            string on = Listed(array);
            string i = ChainName("i", call);
            // A value the loop reads each time: as it is where it is a number written out, else a local before it
            int inner = depth;
            string once(ExpressionSyntax value, string wanted, string type)
            {
                if (model.GetConstantValue(value).HasValue && !IsNull(value))
                    return Operand(value);
                string local = ChainName(wanted, call);
                if (inner == depth)
                {
                    Line(depth, "{");
                    inner++;
                }
                Line(inner, type + " " + local + " = " + Expression(value) + ";");
                return local;
            }
            string at(string start, string step) => start == null || start == "0" ? step : start + " + " + step;
            switch (name)
            {
                case "Clear":
                case "Fill":
                {
                    // Clear(array), Clear(array, at, count), Fill(array, value), Fill(array, value, at, count)
                    int ranged = name == "Clear" ? 1 : 2;
                    string value = name == "Clear" ? "default" : once(args[1], "value", TypeName(element, call));
                    string start = args.Count > ranged ? once(args[ranged], "start", "int") : null;
                    string count = args.Count > ranged ? once(args[ranged + 1], "count", "int") : on + ".count";
                    Line(inner, "for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++) " + on + "[" + at(start, i) + "] = " + value + ";");
                    break;
                }
                case "Reverse":
                {
                    string start = args.Count > 1 ? once(args[1], "start", "int") : null;
                    string count = args.Count > 1 ? once(args[2], "count", "int") : on + ".count";
                    string swapped = ChainName("swapped", call);
                    string low = at(start, i), high = at(start, count + " - 1 - " + i);
                    Line(inner, "for (int " + i + " = 0; " + i + " < " + count + " / 2; " + i + "++)");
                    Line(inner, "{");
                    Line(inner + 1, "var " + swapped + " = " + on + "[" + low + "];");
                    Line(inner + 1, on + "[" + low + "] = " + on + "[" + high + "];");
                    Line(inner + 1, on + "[" + high + "] = " + swapped + ";");
                    Line(inner, "}");
                    break;
                }
                default:
                {
                    // Copy(from, into, count), Copy(from, at, into, at, count)
                    string from = Listed(args[0]);
                    string read = args.Count == 5 ? once(args[1], "from", "int") : null;
                    string write = args.Count == 5 ? once(args[3], "start", "int") : null;
                    string count = once(args[args.Count - 1], "count", "int");
                    string forward = on + "[" + at(write, i) + "] = " + from + "[" + at(read, i) + "];";
                    // Within one array a part moved up goes from its end, so that nothing is read after it is written
                    bool one = from != on && args.Count == 5 && !IsFixedArray(args[0]) && !IsFixedArray(array) && MayBeOne(model.GetTypeInfo(args[0]).Type, model.GetTypeInfo(array).Type, args[0]);
                    if ((from == on || one) && args.Count == 5)
                    {
                        string up = "for (int " + i + " = " + count + " - 1; " + i + " >= 0; " + i + "--) " + forward;
                        string down = "for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++) " + forward;
                        if (model.GetConstantValue(args[1]) is { HasValue: true, Value: int first } && model.GetConstantValue(args[3]) is { HasValue: true, Value: int second })
                            Line(inner, second > first ? up : down);
                        else
                        {
                            Line(inner, "if (" + write + " > " + read + ") " + up);
                            Line(inner, "else " + down);
                        }
                    }
                    else if (from != on)
                        Line(inner, "for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++) " + forward);
                    break;
                }
            }
            if (inner != depth)
                Line(depth, "}");
            return true;
        }

        // ---- Every value of an enum ----

        // `Enum.GetValues(typeof(Kind))`, or `Enum.GetNames(typeof(Kind))` where only its Length is asked: the enum. Null
        // for anything else.
        INamedTypeSymbol EveryValue(ExpressionSyntax e, CachedModel m)
        {
            // `Enum.GetValues<Kind>()`
            if (Strip(e) is InvocationExpressionSyntax typed && m.GetSymbolInfo(typed).Symbol is IMethodSymbol { IsGenericMethod: true, Name: "GetValues", ContainingType: { SpecialType: SpecialType.System_Enum } } generic)
                return generic.TypeArguments[0] as INamedTypeSymbol;
            if (!(Strip(e) is InvocationExpressionSyntax call) || call.ArgumentList.Arguments.Count != 1 || !(Strip(call.ArgumentList.Arguments[0].Expression) is TypeOfExpressionSyntax of)
                || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.ContainingType?.SpecialType != SpecialType.System_Enum)
                return null;
            bool asked = method.Name == "GetValues" || method.Name == "GetNames" && call.Parent is MemberAccessExpressionSyntax length && length.Name.Identifier.ValueText == "Length";
            return asked && m.GetTypeInfo(of.Type).Type is INamedTypeSymbol { TypeKind: TypeKind.Enum } type ? type : null;
        }

        string EveryValueText(ExpressionSyntax at, INamedTypeSymbol type)
        {
            // .NET gives them from the least number to the largest, a negative one after the others; Purr as they are written
            var numbers = type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).Select(f => unchecked((ulong)Convert.ToInt64(f.ConstantValue, CultureInfo.InvariantCulture))).ToList();
            for (int k = 1; k < numbers.Count; k++)
                if (numbers[k] < numbers[k - 1])
                    return RefuseAt(at, "PCS0200", $"`{type.Name}`'s values aren't declared in order, so `Enum.GetValues` would give them in another order than they are written. Declare them from the smallest number to the largest.");
            return TypeName(type, at) + ".Values()";
        }

        // `(Kind[])Enum.GetValues(typeof(Kind))`: the array written out, which is a list here as any other. A loop goes
        // through them as they are.
        string EveryValueArray(CastExpressionSyntax cast)
        {
            if (!(EveryValue(cast.Expression, model) is INamedTypeSymbol type))
                return null;
            string values = EveryValueText(cast, type);
            SyntaxNode at = cast;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            if (at.Parent is ForEachStatementSyntax || at.Parent is MemberAccessExpressionSyntax || at.Parent is ElementAccessExpressionSyntax || !values.EndsWith(".Values()", StringComparison.Ordinal))
                return values;
            string name = TypeName(type, cast);
            return "[" + string.Join(", ", type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).Select(f => name + "." + f.Name)) + "]";
        }
    }
}
