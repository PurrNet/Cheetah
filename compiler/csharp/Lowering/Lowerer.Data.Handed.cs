// An object of the game's data that a method is handed and stores:
//
//     public void Take(Item item) { item.owner = id; items.Add(item); }
//     bag.Take(new Item { id = 3 });
//
// In C# there is one object, which the caller and the list both have. A value is copied, and the two come to the same
// where the caller gives it up: so the parameter is a value of the method's own, as one made there with `new` is, and
// each call is held to what a store of its argument is (DataStored): made there, or taken out of where it was, and not
// changed after. A caller that hands nothing over is refused, so inside such a method the parameter is never `null`.
//

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        readonly Dictionary<ISymbol, string> dataHandedOver = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);

        // Where a method stores what it is handed through a parameter, itself or by a method it hands it on to. Null
        // where it doesn't, and for a method another class may write again.
        string ParameterStored(IParameterSymbol parameter)
        {
            if (parameter == null || parameter.RefKind != RefKind.None || !(parameter.Type is INamedTypeSymbol type) || !IsDataClass(type))
                return null;
            parameter = parameter.OriginalDefinition;
            if (dataHandedOver.TryGetValue(parameter, out var known))
                return known;
            dataHandedOver[parameter] = null; // (one that hands it on to itself)
            if (!(parameter.ContainingSymbol is IMethodSymbol owner) || owner.IsVirtual || owner.IsOverride || owner.IsAbstract || !(owner.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax) || !(syntax is MethodDeclarationSyntax || syntax is ConstructorDeclarationSyntax)
                || owner.ContainingType.AllInterfaces.Any(i => i.GetMembers(owner.Name).Any(m => Same(owner.ContainingType.FindImplementationForInterfaceMember(m), owner))))
                return null;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                foreach (var id in syntax.Under<IdentifierNameSyntax>())
                    if (id.Identifier.ValueText == parameter.Name && Same(model.GetSymbolInfo(id).Symbol, parameter) && StoresIn(id) is string place)
                        return dataHandedOver[parameter] = place;
                return null;
            }
            finally
            {
                model = saved;
            }
        }

        // Where a line stores what a name holds. Null for a name that is only read.
        string StoresIn(IdentifierNameSyntax id)
        {
            SyntaxNode at = id;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            switch (at.Parent)
            {
                case AssignmentExpressionSyntax set when set.Right == at && set.IsKind(SyntaxKind.SimpleAssignmentExpression):
                    return set.Parent is InitializerExpressionSyntax || !(model.GetSymbolInfo(set.Left).Symbol is ILocalSymbol || model.GetSymbolInfo(set.Left).Symbol is IParameterSymbol) ? (set.Left is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax } own ? own.Name : set.Left).ToString() : null;
                case InitializerExpressionSyntax list when list.IsKind(SyntaxKind.CollectionInitializerExpression) || list.IsKind(SyntaxKind.ArrayInitializerExpression):
                    return "a new list";
                case ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax call } } argument when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                    return Stores(call, method) ? ((MemberAccessExpressionSyntax)call.Expression).Expression.ToString() : ParameterStored(ParameterOf(argument));
                case ArgumentSyntax { Parent: ArgumentListSyntax { Parent: BaseObjectCreationExpressionSyntax _ } } kept:
                    return ParameterStored(ParameterOf(kept));
            }
            return null;
        }

        // A parameter of the method being read that it stores.
        bool IsHandedOver(ISymbol symbol) => symbol is IParameterSymbol parameter && ParameterStored(parameter) != null;

        // An argument a method stores: held to what a store of it here would be.
        void DataHanded(ArgumentSyntax argument, IMethodSymbol method)
        {
            var parameter = ParameterOf(argument);
            if (!(ParameterStored(parameter) is string place))
                return;
            var value = Strip(argument.Expression);
            DataStored(value, $"`{place}` (by `{(method.MethodKind == MethodKind.Constructor ? "new " + method.ContainingType.Name : method.Name)}`)");
            // `line.TryDequeue(out var next); Lay(next);`, of a method that asks whether it was handed one
            if (OwnedLocal(value) is ILocalSymbol local && local.DeclaringSyntaxReferences[0].GetSyntax() is SingleVariableDesignationSyntax named && named.Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault() is InvocationExpressionSyntax gives
                && gives.Parent is ExpressionStatementSyntax && AsksForNone(parameter))
                RefuseAt(argument, "PCS0535", $"`{local.Name}` is never `null` in simulated code. Test what `{Brief(gives.Expression)}` returns: `if ({Brief(gives)}) ...`.");
        }

        // Whether a method tests a parameter for `null`.
        bool AsksForNone(IParameterSymbol parameter)
        {
            var syntax = parameter.ContainingSymbol.DeclaringSyntaxReferences[0].GetSyntax();
            var m = ModelOf(syntax);
            return syntax.Under<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == parameter.Name && (NoneTested(id, out _)
                || id.Parent is ArgumentSyntax on && on.Parent.Parent is InvocationExpressionSyntax call && !SyntaxFactory.AreEquivalent(call, syntax) && m.GetSymbolInfo(call).Symbol is IMethodSymbol next && !Same(next.OriginalDefinition, parameter.ContainingSymbol)
                    && ParameterIn(on, m) is IParameterSymbol other && ParameterStored(other) != null && AsksForNone(other)));
        }

        IParameterSymbol ParameterIn(ArgumentSyntax argument, CachedModel m)
        {
            var saved = model;
            model = m;
            try
            {
                return ParameterOf(argument);
            }
            finally
            {
                model = saved;
            }
        }

        // `item == null`, `item is null`, `item is not null`, `item is { }`: whether it holds of one that is there.
        static bool NoneTested(ExpressionSyntax e, out bool holds)
        {
            holds = false;
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            switch (at.Parent)
            {
                case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) || IsNull(b.Right)):
                    holds = b.IsKind(SyntaxKind.NotEqualsExpression);
                    return true;
                case IsPatternExpressionSyntax asked when asked.Expression == at:
                {
                    var pattern = asked.Pattern;
                    holds = true;
                    for (; pattern is UnaryPatternSyntax not; pattern = not.Pattern)
                        holds = !holds;
                    if (pattern is ConstantPatternSyntax none && IsNull(none.Expression))
                    {
                        holds = !holds;
                        return true;
                    }
                    return pattern is RecursivePatternSyntax { Type: null, PositionalPatternClause: null, Designation: null, PropertyPatternClause: { Subpatterns: { Count: 0 } } };
                }
            }
            return false;
        }

        // Whether code after a line never runs once the line has: the other branch of an `if`, or past a block that ends
        // by leaving the method, or the loop both are in.
        static bool RunsApart(SyntaxNode from, SyntaxNode use)
        {
            foreach (var around in from.AncestorsAndSelf())
            {
                if (around is MemberDeclarationSyntax || around is AnonymousFunctionExpressionSyntax)
                    return false;
                if (around.Span.Contains(use.Span))
                {
                    if (around is IfStatementSyntax test && test.Else != null && test.Statement.Span.Contains(from.Span) && test.Else.Span.Contains(use.Span))
                        return true;
                    continue;
                }
                if (around is BlockSyntax block && block.Statements.LastOrDefault() is StatementSyntax last && (last is ReturnStatementSyntax || last is ThrowStatementSyntax))
                    return !last.Span.Contains(use.Span);
            }
            return from.Ancestors().Where(IsLoop).Any(loop => loop.Span.Contains(use.Span) && LoopEnds(from, loop) is BlockSyntax ends && !ends.Span.Contains(use.Span));
        }
    }
}
