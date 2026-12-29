// A data class's method that has itself replaced, and then uses its own fields:
//
//     public override void Tick(Guard guard)
//     {
//         if (guard.seesPlayer)
//             guard.ChangeState(new ChaseState());    // `guard.current = next;`
//         elapsed += Match.deltaTime;
//     }
//
// In C# `elapsed` is still the old state's, which nothing holds any more. The simulation keeps the object in the place
// that is replaced, so there it would be the new state's: it is refused (PCS0536), with where to put the `return`. Only
// what may run after the change is: a change that returns, or whose `break` leaves the code, is as it reads.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    partial class Lowerer
    {
        void DataReplaced(SyntaxNode body, IMethodSymbol method)
        {
            // (One that changes none of its fields is called on a copy, which nothing replaces)
            if (!IsMember(method) || !IsDataClass(method.ContainingType) || !Changes(method, null))
                return;
            var own = method.ContainingType.OriginalDefinition;
            List<SyntaxNode> uses = null;
            foreach (var e in DataEvents(body))
            {
                if (!(e.Reaches || e.Calls != null ? Replaces(e.Calls, IsBaseCall(e), own) : ReplacedBy(e, own)))
                    continue;
                uses ??= OwnUses(body, own).ToList();
                if (uses.Count == 0)
                    return;
                var after = RunsAfter(e.Node, body);
                var use = uses.FirstOrDefault(u => !e.Node.Span.Contains(u.Span) && after.Any(r => r.Node.Span.Contains(u.Span) && u.SpanStart >= r.From));
                if (use == null)
                    continue;
                RefuseAt(use, "PCS0536", $"`{Brief(e.Node)}` may replace this `{own.Name}`, so `{Brief(use)}` here could be the new one's. Add `return;` after `{Brief(e.Node)}`, or move this line above it.");
                return;
            }
        }

        // Whether an event gives a place that may hold the object another one, or shifts the list it is in. A place
        // inside the object itself holds another.
        static bool ReplacedBy(DataEvent e, INamedTypeSymbol own) => e.Whole.Any(place =>
            !place.IsStatic && !Same(DataKeyOf(place.ContainingType), DataKey(own))
            && (place is IFieldSymbol f ? f.Type : (place as IPropertySymbol)?.Type) is ITypeSymbol type && DataIn(type).Any(held => WithinData(held, own)));

        static ISymbol DataKeyOf(INamedTypeSymbol type) => type == null ? null : DataKey(type);

        // `base.Tick(guard)` runs the base's own body, never one that overrides it
        static bool IsBaseCall(DataEvent e) => e.Node is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Expression: BaseExpressionSyntax _ } };

        readonly Dictionary<(IMethodSymbol, bool, INamedTypeSymbol), bool> dataReplaces = new Dictionary<(IMethodSymbol, bool, INamedTypeSymbol), bool>();

        // Whether a method, or one it calls, does so. A call of a method a class overrides may run any of its bodies,
        // but by `base` (`based`) only the one it names. What can't be followed (a delegate) is taken to replace nothing.
        bool Replaces(IMethodSymbol method, bool based, INamedTypeSymbol own)
        {
            if (method == null)
                return false;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (dataReplaces.TryGetValue((method, based, own), out var known))
                return known;
            bool replaces = false;
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var left = new Queue<IMethodSymbol>();
            void run(IMethodSymbol called, bool byBase)
            {
                foreach (var body in byBase ? Enumerable.Empty<IMethodSymbol>() : FamilyFilling(called))
                    if (seen.Add(body.OriginalDefinition))
                        left.Enqueue(body.OriginalDefinition);
                if (seen.Add(called))
                    left.Enqueue(called);
            }
            run(method, based);
            var saved = model;
            try
            {
                while (left.Count > 0 && !replaces)
                {
                    var next = left.Dequeue();
                    if (!(next.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode syntax))
                        continue;
                    model = ModelOf(syntax.SyntaxTree);
                    foreach (var e in DataEvents(syntax))
                    {
                        if (!e.Reaches && e.Calls == null)
                            replaces |= ReplacedBy(e, own);
                        else if (e.Calls != null)
                            run((e.Calls.ReducedFrom ?? e.Calls).OriginalDefinition, IsBaseCall(e));
                    }
                }
            }
            finally
            {
                model = saved;
            }
            return dataReplaces[(method, based, own)] = replaces;
        }

        // What of a body uses the object it runs for: a field of it, a method of it, `this`
        IEnumerable<SyntaxNode> OwnUses(SyntaxNode body, INamedTypeSymbol own)
        {
            foreach (var node in body.DescendantNodes())
            {
                if (node is ThisExpressionSyntax || node is BaseExpressionSyntax)
                    yield return node.Parent is MemberAccessExpressionSyntax read ? read : node;
                else if (node is IdentifierNameSyntax name && !(name.Parent is MemberAccessExpressionSyntax access && access.Name == name)
                    && !(name.Parent is MemberBindingExpressionSyntax) && !(name.Parent is NameColonSyntax)
                    && !(name.Parent is AssignmentExpressionSyntax { Parent: InitializerExpressionSyntax } set && set.Left == name)
                    && model.GetSymbolInfo(name).Symbol is ISymbol symbol && !symbol.IsStatic
                    && (symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary })
                    && symbol.ContainingType is INamedTypeSymbol of && Same(DataKey(of), DataKey(own)))
                    yield return name;
            }
        }

        // What may run after `node` in a body: each part of it, and from where in that part
        List<(SyntaxNode Node, int From)> RunsAfter(SyntaxNode node, SyntaxNode body)
        {
            var parts = new List<(SyntaxNode Node, int From)>();
            // Whether the end of what `at` is can be reached, and whether a `break` or a `continue` leaves it
            bool ends = true, breaks = false, continues = false;
            for (var at = node; at != body && at.Parent != null; at = at.Parent)
            {
                var parent = at.Parent;
                if (parent is AnonymousFunctionExpressionSyntax || parent is LocalFunctionStatementSyntax)
                    break;
                if (at is StatementSyntax statement && (parent is BlockSyntax || parent is SwitchSectionSyntax))
                {
                    var list = parent is BlockSyntax block ? block.Statements : ((SwitchSectionSyntax)parent).Statements;
                    int next = list.IndexOf(statement) + 1;
                    if (!ends || next >= list.Count)
                        continue;
                    parts.Add((parent, at.Span.End));
                    var flow = ((SemanticModel)model).AnalyzeControlFlow(list[next], list[list.Count - 1]);
                    ends = !flow.Succeeded || flow.EndPointIsReachable;
                    foreach (var exit in flow.Succeeded ? flow.ExitPoints : Enumerable.Empty<SyntaxNode>())
                    {
                        breaks |= exit is BreakStatementSyntax;
                        continues |= exit is ContinueStatementSyntax;
                        if (exit is GotoStatementSyntax)
                            parts.Add((body, 0));
                    }
                }
                else if (IsLoop(parent) || parent is ForEachVariableStatementSyntax)
                {
                    // (its next turn: all of it)
                    if (ends || continues)
                        parts.Add((parent, 0));
                    ends |= breaks || continues;
                    breaks = continues = false;
                }
                else if (parent is SwitchStatementSyntax)
                {
                    if (!(at is SwitchSectionSyntax))
                        parts.Add((parent, at.Span.End));
                    ends |= breaks;
                    breaks = false;
                }
                else if (parent is AssignmentExpressionSyntax set && set.Right == at)
                    parts.Add((set.Left, 0));
                else if (parent is ConditionalExpressionSyntax either && either.Condition != at || parent is IfStatementSyntax test && test.Condition != at)
                    continue;
                else if (ends)
                    parts.Add((parent, at.Span.End));
            }
            return parts;
        }
    }
}
