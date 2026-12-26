// A GameObject field the simulation's code uses as an object is the match's: `public GameObject blade;` and
// `blade.SetActive(raised);`, `if (blade.activeSelf)`, `held = blade;`, `var it = blade;` or `blade.layer = 3;` in a
// [Simulate], [On<T>] or [Command] method, or in a method one calls. Which object is in the field is the Inspector's to
// say, so it needs no simulated class of its own: the bake makes it an entity, as any object a simulated field is set to.
// A field only a View or plain C# uses stays Unity's (Identity.Objects), and so does one the simulation asks only what
// Unity alone has (its `Light`), or only whether it is on where a View or plain C# turns it: that is each machine's.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether a naming of a field uses the object in it, or one of those in it, as the match's in code the simulation runs
        bool UsedBySimulation(List<SimpleNameSyntax> names, HashSet<ISymbol> reached)
        {
            if (names.Any(name => UsedBySimulation(name, reached, read: false)))
                return true;
            return names.Any(name => UsedBySimulation(name, reached, read: true)) && !names.Any(name => ModelOf(name.SyntaxTree) is CachedModel m && Turns(Whole(name), m));
        }

        // (...with `read`, only asking whether it is on counts too)
        bool UsedBySimulation(SimpleNameSyntax name, HashSet<ISymbol> reached, bool read)
        {
            var syntax = name.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault();
            if (IsGodotHost || syntax == null)
                return false;
            var m = ModelOf(syntax.SyntaxTree);
            if (!HoldsEntityObject(m.GetTypeInfo(name).Type))
                return false;
            // (What a lambda does is done when something calls it: a `View`'s on each machine)
            return m.GetDeclaredSymbol(syntax) is IMethodSymbol method && RunBySimulation(method, reached, new HashSet<ISymbol>(SymbolEqualityComparer.Default))
                && !name.Ancestors().TakeWhile(at => at != syntax).Any(at => at is AnonymousFunctionExpressionSyntax)
                && UsesObject(Whole(name), m, read, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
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

        // Whether a line uses `value` as the match's object: it turns it, asks whether it is on, sets its layer or its tag,
        // or keeps it in a field or a local that is one (`held = blade;`, `var it = raised ? up : down;`)
        bool UsesObject(ExpressionSyntax value, CachedModel m, bool read, HashSet<ISymbol> seen)
        {
            if (read && AskedActive(value, m) || Turns(value, m))
                return true;
            switch (Up(value))
            {
                case ConditionalExpressionSyntax either when Strip(either.Condition) != value:
                    return UsesObject(either, m, read, seen);
                case BinaryExpressionSyntax otherwise when otherwise.IsKind(SyntaxKind.CoalesceExpression):
                    return UsesObject(otherwise, m, read, seen);
                case ElementAccessExpressionSyntax element when Strip(element.Expression) == value:
                    return UsesObject(element, m, read, seen);
                // `held = muzzle.gameObject;`, `var it = blade.transform;`
                case MemberAccessExpressionSyntax of when Strip(of.Expression) == value && of.Name.Identifier.ValueText is "gameObject" or "transform" && IsEntityObject(m.GetTypeInfo(of).Type):
                    return UsesObject(of, m, read, seen);
                case ForEachStatementSyntax loop when Strip(loop.Expression) == value:
                    return m.GetDeclaredSymbol(loop) is ILocalSymbol each && LocalUsed(each, loop.Statement, m, read, seen);
                case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax made }:
                    return m.GetDeclaredSymbol(made) is ILocalSymbol local && LocalUsed(local, made.Ancestors().OfType<MethodDeclarationSyntax>().First(), m, read, seen);
                case MemberAccessExpressionSyntax access when Strip(access.Expression) == value && access.Name.Identifier.ValueText is "layer" or "tag":
                    return Up(access) is AssignmentExpressionSyntax asks && Strip(asks.Left) == access;
                // Set to an object of the match's or to none, or an object of the match's set to it
                case AssignmentExpressionSyntax set when set.IsKind(SyntaxKind.SimpleAssignmentExpression):
                    return Strip(set.Left) == value ? MayBeMatchs(set.Right, m)
                        : m.GetSymbolInfo(Strip(set.Left)).Symbol is ILocalSymbol to ? LocalUsed(to, set.Ancestors().OfType<MethodDeclarationSyntax>().First(), m, read, seen)
                        : MayBeMatchs(set.Left, m);
            }
            return false;
        }

        bool LocalUsed(ILocalSymbol local, SyntaxNode within, CachedModel m, bool read, HashSet<ISymbol> seen) =>
            HoldsEntityObject(local.Type) && seen.Add(local) && within.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>()
                .Any(name => name.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(name).Symbol, local) && (UsesObject(name, m, read, seen) || AskedPlace(name, m)));

        // ...or asks it its place, which is the match's: `it.transform.position`, `it.position`
        static bool AskedPlace(ExpressionSyntax value, CachedModel m) =>
            Up(value) is MemberAccessExpressionSyntax access && Strip(access.Expression) == value && m.GetSymbolInfo(access).Symbol is IPropertySymbol { Name: not "name" } asked
                && IsUnity(asked.ContainingType) && (asked.Name == "transform" || asked.ContainingType.Name == "Transform");

        // Whether an object may be the match's: none, one in a field of a simulated class, which is asked of in turn, or
        // an entity as it is
        bool MayBeMatchs(ExpressionSyntax value, CachedModel m)
        {
            value = Strip(value);
            if (value is ConditionalExpressionSyntax either)
                return MayBeMatchs(either.WhenTrue, m) && MayBeMatchs(either.WhenFalse, m);
            if (value is ElementAccessExpressionSyntax element)
                return MayBeMatchs(element.Expression, m);
            return IsNull(value) || IsEntityValue(value, m)
                || m.GetSymbolInfo(value).Symbol is ISymbol held && (held is IFieldSymbol || held is IPropertySymbol property && IsAutoProperty(property))
                    && HoldsEntityObject(m.GetTypeInfo(value).Type) && IsIdentity(held.ContainingType) && !prefabs.Contains(held);
        }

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
