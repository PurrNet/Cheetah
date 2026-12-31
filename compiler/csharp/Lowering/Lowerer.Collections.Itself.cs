// A property's `set` handed the array that its element is in: `rows[0].From = rows;`. C# runs the `set` on the element where
// it is, so `value` shows what it changes. The simulation hands it a copy, which doesn't, and nothing would say so. So an
// element of a list isn't set in place where the property's type can hold its array (PCS0015): a copy of the element is set
// and put back, which is the same in both. (A fixed array's element always was set in place, and still is.)

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        readonly HashSet<SyntaxNode> setItself = new HashSet<SyntaxNode>(); // The assignments refused here, of which nothing more is said

        void SetsOfItself(SyntaxNode body)
        {
            foreach (var set in body.Under<AssignmentExpressionSyntax>())
            {
                var left = Strip(set.Left);
                if (!IsSetByCode(left) || !(ElementSet(left) is ElementAccessExpressionSyntax element) || !CanBeIn(element.Expression, model.GetTypeInfo(left).Type) || !setItself.Add(set))
                    continue;
                string type = model.GetTypeInfo(element).Type.Name, copy = type.Length > 0 ? char.ToLowerInvariant(type[0]) + type.Substring(1) : "taken";
                // (`.From` of `rows[0].From`, and of `row.From` after `ref var row = ref rows[0];`)
                string rest = left.ToString().Substring(left.Span.Contains(element.Span) ? element.Span.End - left.SpanStart : left.ToString().IndexOf('.'));
                string given = IsShared(model.GetTypeInfo(set.Right).Type) && IsPlace(set.Right) ? CopyOf(model.GetTypeInfo(set.Right).Type, set.Right.ToString()) : Short(set.Right);
                RefuseAt(left, "PCS0015", $"`{Short(left)}` can't be set in place: its `set` may be given the array that `{element}` is in, and simulated code gives it a copy from before. "
                    + $"Change a copy and put it back: `var {copy} = {element}; {copy}{rest} {set.OperatorToken.Text} {given}; {element} = {copy};`");
            }
        }

        // The array's element that a property's `set` changes where it is: `rows[0]` of `rows[0].top.From`. None of
        // `rows[0].owner.From`, whose `owner` is an object of its own
        ElementAccessExpressionSyntax ElementSet(ExpressionSyntax left)
        {
            foreach (var part in ChainThrough(left).Skip(1))
                if (model.GetTypeInfo(part).Type?.TypeKind != TypeKind.Struct)
                    return null;
                else if (part is ElementAccessExpressionSyntax element)
                    return element;
            return Written(left).Skip(1).Select(InElement).FirstOrDefault(element => element != null); // (`ref var row = ref rows[0];`)
        }

        // Whether a value of `type` can have `array` in it, or be it: not one that's only ever read by index, which nothing has whole
        bool CanBeIn(ExpressionSyntax array, ITypeSymbol type) =>
            model.GetTypeInfo(array).Type is IArrayTypeSymbol of && !IsFixedArray(array) && CanHold(type, of.ElementType, new HashSet<ISymbol>(SymbolEqualityComparer.Default))
            && !(model.GetSymbolInfo(array).Symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { } first } declared
                && Strip(first.Value) is ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax or InitializerExpressionSyntax && OnlyIndexed(declared, local));

        // Whether a type can hold an array of `element`, or is one
        static bool CanHold(ITypeSymbol type, ITypeSymbol element, HashSet<ISymbol> seen)
        {
            if (type is IArrayTypeSymbol array)
                return Same(array.ElementType, element) || CanHold(array.ElementType, element, seen);
            if (!(type is INamedTypeSymbol named) || named.SpecialType is SpecialType.System_Object or SpecialType.System_Array)
                return true;
            // (`IReadOnlyList<Row>` can be the array, and a `List<Row>` is of copies)
            if (named.TypeArguments.Any(of => named.TypeKind == TypeKind.Interface && Same(of, element) || CanHold(of, element, seen)))
                return true;
            return (named.TypeKind == TypeKind.Struct || IsDataClass(named)) && named.DeclaringSyntaxReferences.Length > 0 && seen.Add(named)
                && named.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && CanHold(f.Type, element, seen));
        }
    }
}
