// A GameObject field the simulation's code turns on or off is the match's: `public GameObject blade;` and
// `blade.SetActive(raised);` in a [Simulate], [On<T>] or [Command] method, or in a method one calls. Which object is in
// the field is the Inspector's to say, so it needs no simulated class of its own: the bake makes it an entity, as any
// object a simulated field is set to. A field only a View or plain C# turns stays Unity's (Identity.Objects), and so
// does one the simulation only asks whether it is on, as what plain C# turned is each machine's.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether a naming of a field turns the object in it, or one of those in it, in code the simulation runs
        bool TurnedBySimulation(SimpleNameSyntax name, HashSet<ISymbol> reached)
        {
            var syntax = name.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
            if (IsGodotHost || syntax == null || !MayTurn(syntax))
                return false;
            var m = ModelOf(syntax.SyntaxTree);
            // (What a lambda does is done when something calls it: a `View`'s on each machine)
            return m.GetDeclaredSymbol(syntax) is IMethodSymbol method && RunBySimulation(method, reached, new HashSet<ISymbol>(SymbolEqualityComparer.Default))
                && !name.Ancestors().TakeWhile(at => at != syntax).Any(at => at is AnonymousFunctionExpressionSyntax)
                && Turns(name.Parent is MemberAccessExpressionSyntax through && through.Name == name ? (ExpressionSyntax)through : name, m);
        }

        // Whether the simulation runs a method, and not only through what each machine shows: a [View], a [ViewCall] or a
        // `View(...)` that a simulated line names reaches what it calls too (Reached is the careful side)
        bool RunBySimulation(IMethodSymbol method, HashSet<ISymbol> reached, HashSet<ISymbol> seen)
        {
            method = method.OriginalDefinition;
            if (!reached.Contains(method) || MovedToPlain(method) || IsCalledView(method) || !seen.Add(method))
                return false;
            if (Entries.Any(k => Has(method, k)) || method.IsVirtual || method.IsOverride || method.IsAbstract)
                return true;
            // (One that nothing names is one the simulation runs by its name, or the Inspector's listener)
            var callers = UsesOf(method).Select(use => InViewLambda(use.Key, use.Value) ? null
                : use.Key.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax within ? use.Value.GetDeclaredSymbol(within) as IMethodSymbol : null).ToList();
            return callers.Count == 0 || callers.Any(caller => caller != null && RunBySimulation(caller, reached, seen));
        }

        // By its text alone: a `SetActive`, or a call of a method that may turn what it is handed
        bool MayTurn(MethodDeclarationSyntax syntax) =>
            syntax.Under<InvocationExpressionSyntax>().Any(call => CalledName(call) is string called && (called == TurnsActive || TurnNames().Contains(called)));

        // Whether a line turns `value`, a GameObject or a list of them: `x.SetActive(on)`, `x?.SetActive(on)`,
        // `x[i].SetActive(on)`, a `foreach` whose item is turned, a list's `ForEach` whose lambda turns what it is
        // handed, or a method that turns what it is handed (Identity.Active.Helpers)
        bool Turns(ExpressionSyntax value, CachedModel m)
        {
            switch (Up(value))
            {
                case ElementAccessExpressionSyntax element when Strip(element.Expression) == value:
                    return Turns(element, m);
                case ForEachStatementSyntax loop when Strip(loop.Expression) == value:
                    return m.GetDeclaredSymbol(loop) is ILocalSymbol each && TurnsIn(loop.Statement, each, m);
                case MemberAccessExpressionSyntax access when Strip(access.Expression) == value && access.Parent is InvocationExpressionSyntax call && call.Expression == access:
                    return IsTurn(call, m) || TurnBelow(call, m, NoneTurned, value) != null
                        || access.Name.Identifier.ValueText == "ForEach" && call.ArgumentList.Arguments.Count == 1 && Strip(call.ArgumentList.Arguments[0].Expression) is LambdaExpressionSyntax lambda
                            && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsCollection(method.ContainingType, "List")
                            && m.GetSymbolInfo(lambda).Symbol is IMethodSymbol { Parameters: { Length: 1 } } handed && TurnsIn(lambda.Body, handed.Parameters[0], m);
                case ConditionalAccessExpressionSyntax maybe when Strip(maybe.Expression) == value && maybe.WhenNotNull is InvocationExpressionSyntax call:
                    return IsTurn(call, m);
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call:
                    return TurnBelow(call, m, NoneTurned, argument.Expression) != null;
            }
            return false;
        }

        bool TurnsIn(SyntaxNode within, ISymbol item, CachedModel m) =>
            within.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(name => name.Identifier.ValueText == item.Name && Same(m.GetSymbolInfo(name).Symbol, item) && Turns(name, m));

        // ---- One the code only turns ----

        // Whether all the game's simulated classes ask of the object in a GameObject field is to turn, whether it is on,
        // whether there is one, and what only Unity has of it (its `Image`): never its place. Its facts say so
        // (`"turned"`): a panel of a canvas is where its layout has it, which its Transform in the scene's file isn't, so
        // the bake gives one no place in the match (compiler/cli/unity_referenced.inc).
        string TurnedFact(ISymbol member, ITypeSymbol type) =>
            objectFields.Contains(member) && ((ElementOf(type) ?? type) is INamedTypeSymbol { Name: "GameObject" })
            && UsesOf(member).Where(use => !(use.Key.Ancestors().OfType<TypeDeclarationSyntax>().FirstOrDefault() is TypeDeclarationSyntax inside
                    && use.Value.GetDeclaredSymbol(inside) is INamedTypeSymbol owner && !IsIdentity(owner) && IsUnityOwn(owner)))
                .All(use => OnlyTurned(use.Key.Parent is MemberAccessExpressionSyntax through && through.Name == use.Key ? through : use.Key, use.Value, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                ? ", \"turned\": true" : "";

        bool OnlyTurned(ExpressionSyntax value, CachedModel m, HashSet<ISymbol> seen)
        {
            switch (Up(value))
            {
                case ElementAccessExpressionSyntax element when Strip(element.Expression) == value:
                    return OnlyTurned(element, m, seen);
                case ForEachStatementSyntax loop when Strip(loop.Expression) == value:
                    return m.GetDeclaredSymbol(loop) is ILocalSymbol each && OnlyTurnedIn(loop.Statement, each, m, seen);
                case BinaryExpressionSyntax test when test.IsKind(SyntaxKind.EqualsExpression) || test.IsKind(SyntaxKind.NotEqualsExpression):
                    return IsNull(test.Left) || IsNull(test.Right);
                case ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call:
                    return OnlyTurnedBy(call, argument.Expression, m, seen);
                case MemberAccessExpressionSyntax access when Strip(access.Expression) == value && access.Name.Identifier.ValueText is "Length" or "Count":
                    return true;
                case MemberAccessExpressionSyntax access when Strip(access.Expression) == value && access.Parent is InvocationExpressionSyntax call && call.Expression == access
                    && m.GetSymbolInfo(call).Symbol is IMethodSymbol { ReducedFrom: not null }:
                    return OnlyTurnedBy(call, access.Expression, m, seen);
            }
            return AskedActive(value, m) || UnitysUse(value, m);
        }

        // ...by the method of the game's it is handed to
        bool OnlyTurnedBy(InvocationExpressionSyntax call, ExpressionSyntax given, CachedModel m, HashSet<ISymbol> seen)
        {
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                return false;
            var method = (called.ReducedFrom ?? called).OriginalDefinition;
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            var parameter = method.Parameters.FirstOrDefault(p => HandedValue(call, called, p) == given);
            return syntax != null && parameter != null && !method.IsVirtual && !method.IsOverride
                && (!seen.Add(parameter) || OnlyTurnedIn((SyntaxNode)syntax.Body ?? syntax.ExpressionBody, parameter, ModelOf(syntax.SyntaxTree), seen));
        }

        bool OnlyTurnedIn(SyntaxNode within, ISymbol item, CachedModel m, HashSet<ISymbol> seen) =>
            within.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Where(name => name.Identifier.ValueText == item.Name && Same(m.GetSymbolInfo(name).Symbol, item)).All(name => OnlyTurned(name, m, seen));

        static bool IsTurn(InvocationExpressionSyntax call, CachedModel m) =>
            CalledName(call) == TurnsActive && IsActiveMember(m.GetSymbolInfo(call).Symbol);
    }
}
