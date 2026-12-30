// A component the code asks its own entity for, where the same run may have added it:
//
//     if (!HasComponent<Shield>()) gameObject.AddComponent<Shield>();
//     GetComponent<Shield>().power = 3;
//
// What a method takes of its own entity's by GetComponent is a component it needs, a parameter of its system, which then
// runs for the entities that have one. Here it can't be: the method runs for those that have none, to add it. So such a
// call is a reference, `Entity<Shield>(this)`, asked of the World as another entity's is, and what the run added is
// purrc's to find (compiler/src/made.h). So is a local that is given another component later:
//
//     var shield = GetComponent<Shield>();
//     if (shield == null) shield = gameObject.AddComponent<Shield>();
//
// Whether it may have been added is followed through the class's own methods: what this one did before the line, and what
// its callers did before they called it.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Each line that adds a component, the method or the property it's in, and whether it's to the entity its code runs for
        List<(INamedTypeSymbol Type, SyntaxNode Line, ISymbol Member, bool Own)> gameAdds;
        // ...and for a component, by the member: each line that leaves the entity with one, itself or by what it calls
        readonly Dictionary<ITypeSymbol, Dictionary<ISymbol, List<SyntaxNode>>> ownAdders = new Dictionary<ITypeSymbol, Dictionary<ISymbol, List<SyntaxNode>>>(SymbolEqualityComparer.Default);

        // Whether the run may have added a component of `type` to its own entity by the time it gets to `at`, or gets to
        // where it adds one without coming by `at`: the entity may have none, and the code goes on.
        bool AddedBefore(SyntaxNode at, INamedTypeSymbol type)
        {
            var adders = OwnAdders(type);
            return adders.Count > 0 && AddedBefore(at, adders, false, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
        }

        bool AddedBefore(SyntaxNode at, Dictionary<ISymbol, List<SyntaxNode>> adders, bool skipped, HashSet<ISymbol> seen)
        {
            if (!(MemberAt(at) is ISymbol member))
                return false;
            if (adders.TryGetValue(member, out var lines) && lines.Any(line => skipped || MayComeBefore(line, null, at) || Skips(at, line)))
                return true;
            if (!seen.Add(member))
                return false;
            skipped |= Skips(at, null);
            return OwnCalls(member).Any(call => AddedBefore(call, adders, skipped, seen));
        }

        // ...or adds one anywhere in the member `at` is in: what a test of it there says isn't which entities it's for
        bool AddedAround(SyntaxNode at, INamedTypeSymbol type) =>
            AddedBefore(at, type) || MemberAt(at) is ISymbol member && OwnAdders(type).ContainsKey(member);

        // Whether the code may add a component of `type` to any entity after `at`, by a line of the member it's in
        bool AddedAfter(SyntaxNode at, INamedTypeSymbol type) =>
            MemberAt(at) is ISymbol member
            && (OwnAdders(type).TryGetValue(member, out var own) ? own : Enumerable.Empty<SyntaxNode>())
                .Concat(GameAdds().Where(add => Same(add.Member, member) && IsOf(add.Type, type)).Select(add => add.Line))
                .Any(line => MayComeBefore(at, null, line));

        // Whether `e` is a struct the run has added, taken out of the entity: a copy, as `GetComponent` gives one anywhere
        bool IsCopyOfAdded(Facts f, ExpressionSyntax e)
        {
            var symbol = f.Model.GetSymbolInfo(e).Symbol;
            if (symbol is ILocalSymbol local)
                return local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax given }
                    && Strip(given.Value) is InvocationExpressionSyntax taken && IsCopyOfAdded(f, taken) && !PutBack(f, local);
            return symbol is IMethodSymbol { TypeArguments: { Length: 1 } } method && method.TypeArguments[0] is INamedTypeSymbol { TypeKind: TypeKind.Struct } type
                && (ApiOf(method) == Api.AddComponent
                    || ApiOf(method) == Api.GetComponent && SelfEntity(ReceiverOf(e), f) && AddedBefore(e, type));
        }

        static bool IsOf(INamedTypeSymbol type, INamedTypeSymbol asked) => Same(type, asked) || IsUnder(type, asked);

        // Whether the code can get to `line` (null: to its end) without going by `at`: that is in a branch `line` isn't
        static bool Skips(SyntaxNode at, SyntaxNode line)
        {
            for (; at != null && !(at is MemberDeclarationSyntax); at = at.Parent)
                if (IsBranch(at) && (line == null || !at.Span.Contains(line.Span)))
                    return true;
            return false;
        }

        // A piece of code its surroundings may not come to
        static bool IsBranch(SyntaxNode at)
        {
            switch (at.Parent)
            {
                case IfStatementSyntax test: return at != test.Condition;
                case WhileStatementSyntax loop: return at == loop.Statement;
                case ForStatementSyntax loop: return at == loop.Statement;
                case CommonForEachStatementSyntax loop: return at == loop.Statement;
                case SwitchStatementSyntax _: return at is SwitchSectionSyntax;
                case SwitchExpressionArmSyntax _: return true;
                case ConditionalExpressionSyntax choice: return at != choice.Condition;
                case ConditionalAccessExpressionSyntax maybe: return at == maybe.WhenNotNull;
                case BinaryExpressionSyntax both: return at == both.Right && (both.IsKind(SyntaxKind.LogicalAndExpression) || both.IsKind(SyntaxKind.LogicalOrExpression) || both.IsKind(SyntaxKind.CoalesceExpression));
                case LambdaExpressionSyntax lambda: return at == lambda.Body;
                default: return false;
            }
        }

        // The method or the property a line is in
        ISymbol MemberAt(SyntaxNode at)
        {
            var member = at.FirstAncestorOrSelf<MemberDeclarationSyntax>();
            return member is MethodDeclarationSyntax || member is PropertyDeclarationSyntax ? ModelOf(member).GetDeclaredSymbol((SyntaxNode)member)?.OriginalDefinition : null;
        }

        Dictionary<ISymbol, List<SyntaxNode>> OwnAdders(INamedTypeSymbol type)
        {
            if (ownAdders.TryGetValue(type, out var adders))
                return adders;
            ownAdders[type] = adders = new Dictionary<ISymbol, List<SyntaxNode>>(SymbolEqualityComparer.Default);
            var todo = new Queue<ISymbol>();
            void leaves(ISymbol member, SyntaxNode line)
            {
                if (!adders.TryGetValue(member, out var lines))
                {
                    adders[member] = lines = new List<SyntaxNode>();
                    todo.Enqueue(member);
                }
                lines.Add(line);
            }
            foreach (var add in GameAdds())
                if (add.Own && IsOf(add.Type, type))
                    leaves(add.Member, add.Line);
            while (todo.Count > 0)
                foreach (var call in OwnCalls(todo.Dequeue()))
                    if (MemberAt(call) is ISymbol caller)
                        leaves(caller, call);
            return adders;
        }

        List<(INamedTypeSymbol Type, SyntaxNode Line, ISymbol Member, bool Own)> GameAdds()
        {
            if (gameAdds != null)
                return gameAdds;
            gameAdds = new List<(INamedTypeSymbol, SyntaxNode, ISymbol, bool)>();
            foreach (var tree in GameTrees("AddComponent"))
            {
                var m = ModelOf(tree);
                foreach (var name in m.Named("AddComponent"))
                {
                    if (!(CallAt(name) is InvocationExpressionSyntax call) || !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                        continue;
                    var api = ApiOf(method);
                    var type = api == Api.AddComponent ? method.TypeArguments[0]
                        : api == Api.AddComponentValue && call.ArgumentList.Arguments.Count > 0 ? m.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type : null;
                    if (type is INamedTypeSymbol added && MemberAt(call) is ISymbol member)
                        gameAdds.Add((added, call, member, IsOwnNamed(ReceiverOf(call), m)));
                }
            }
            return gameAdds;
        }

        // Where the game's code runs a method, or asks a property, for the entity it runs for itself
        List<SyntaxNode> OwnCalls(ISymbol member)
        {
            if (ownCalls.TryGetValue(member, out var calls))
                return calls;
            ownCalls[member] = calls = new List<SyntaxNode>();
            foreach (var tree in GameTreesOf(member))
            {
                var m = ModelOf(tree);
                foreach (var name in m.Named(member.Name))
                {
                    SyntaxNode at = member is IMethodSymbol ? CallAt(name) : name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? (SyntaxNode)access : name;
                    if (at == null || at.FirstAncestorOrSelf<MemberDeclarationSyntax>() == null || !Reading.CanBe(m.GetSymbolInfo(name).Symbol, member) || !IsOwnNamed(ReceiverOf((ExpressionSyntax)at), m))
                        continue;
                    calls.Add(at);
                }
            }
            return calls;
        }

        readonly Dictionary<ISymbol, List<SyntaxNode>> ownCalls = new Dictionary<ISymbol, List<SyntaxNode>>(SymbolEqualityComparer.Default);

        static InvocationExpressionSyntax CallAt(SimpleNameSyntax name) =>
            name.Parent is MemberBindingExpressionSyntax ? name.Parent.Parent as InvocationExpressionSyntax : CallOf(name);

        // Whether an expression is the entity its code runs for, by its text: `gameObject`, `GetComponent<Shield>()`, and a
        // local given one (before the method is studied: SelfEntity says it after)
        static bool IsOwnNamed(ExpressionSyntax e, CachedModel m)
        {
            for (int depth = 0; depth < 8; depth++)
            {
                if (e == null)
                    return true;
                e = Strip(e);
                if (e is ThisExpressionSyntax || e is BaseExpressionSyntax)
                    return true;
                var symbol = m.GetSymbolInfo(e).Symbol;
                if (symbol is IPropertySymbol p && (p.Name == "transform" || p.Name == "gameObject") && IsUnity(p.ContainingType)
                    || e is InvocationExpressionSyntax && (ApiOf(symbol as IMethodSymbol) == Api.GetComponent || ApiOf(symbol as IMethodSymbol) == Api.AddComponent))
                {
                    e = ReceiverOf(e);
                    continue;
                }
                var declared = (symbol as ILocalSymbol)?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                if (declared is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax given })
                    e = given.Value;
                else if (declared is SingleVariableDesignationSyntax { Parent.Parent.Parent.Parent: InvocationExpressionSyntax tried } && ApiOf(m.GetSymbolInfo(tried).Symbol as IMethodSymbol) == Api.TryGetComponent)
                    e = ReceiverOf(tried);
                else
                    return false;
            }
            return false;
        }
    }
}
