// A list handed to code that waits: a coroutine, or an `async PurrTask` method. In C# it is the caller's list for as long
// as the code runs. In the simulation the code keeps a copy from when it starts, so
//
//  - it misses what changes the caller's list after, where it reads its own after a wait;
//  - the caller misses what it changes.
//
// Both are refused where the call is (PCS0402, and PCS0401 for a struct that holds a list). Not refused: a list nothing
// changes, one read only before the first wait, a copy made on the line (`Volley(new List<int>(targets))`), and a local
// nothing reads or changes after.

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
        void HandedToWaiting(SyntaxNode body)
        {
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol called))
                    continue;
                // `StartCoroutine(nameof(Volley), targets)`
                if (called.DeclaringSyntaxReferences.Length == 0)
                {
                    if (call.ArgumentList.Arguments.Count == 2 && code?.Identity != null && StartedName(model, call) != null && NamedCoroutine(model, code.Identity, call, out _) is IMethodSymbol { Parameters: { Length: > 0 } } named)
                        Handed(named.OriginalDefinition.Parameters[0], call.ArgumentList.Arguments[1].Expression);
                    continue;
                }
                foreach (var parameter in (called.ReducedFrom ?? called).OriginalDefinition.Parameters)
                    Handed(parameter, HandedTo(call, called, parameter));

                void Handed(IParameterSymbol parameter, ExpressionSyntax given)
                {
                    if (given != null && WaitingOf(parameter) is WaitingUse use && Strip(given) is ExpressionSyntax place && IsPlace(place) && !(AnyData() && HoldsChanged(parameter.Type)))
                        HandedWhileWaiting(body, call, place, use);
                }
            }
        }

        void HandedWhileWaiting(SyntaxNode body, InvocationExpressionSyntax call, ExpressionSyntax place, WaitingUse use)
        {
            var type = model.GetTypeInfo(place).Type;
            var from = KeptAt(place);
            var root = model.GetSymbolInfo(ChainThrough(place).Last()).Symbol;
            if (from.Of == null || type == null)
                return;
            bool own = root is ILocalSymbol || root is IParameterSymbol { RefKind: RefKind.None };
            var declared = (root as ILocalSymbol)?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            string id = IsShared(type) ? "PCS0402" : "PCS0401", copy = $"`{use.Method.Name}` gets a copy of `{place}` when it starts, so ";
            string kind = IsShared(type) ? CollectionKind(type) : "struct";
            string instead = own ? $"Keep the {kind} in a field and use that in `{use.Method.Name}`" : $"Use `{place}` in `{use.Method.Name}` instead";
            // (What it was handed is its caller's to say, but for a list this one's own caller has: that is lost there too)
            if (use.Changed != null && (!own || root is IParameterSymbol || body.Under<IdentifierNameSyntax>().Any(read => !call.Span.Contains(read.Span) && Same(model.GetSymbolInfo(read).Symbol, root) && RunsAfter(read, call, declared))))
            {
                RefuseAt(call, id, copy + $"its change to `{use.Changed}` is lost. {instead}.");
                return;
            }
            if (!use.ReadLate)
                return;
            string kept = CopyWhole(type, place.ToString());
            string end = $"{instead}{(kept == null ? "" : $", or hand over a copy: `{kept}`")}.";
            if (!own)
            {
                if (ReachAnywhere(from.Of) >= from.Level)
                    RefuseAt(call, id, copy + $"it misses later changes to it. {end}");
                return;
            }
            // (`yield return Volley(mine);`: over before the next line)
            if (call.Parent is AwaitExpressionSyntax or YieldStatementSyntax || call.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Parent: YieldStatementSyntax } } })
                return;
            foreach (var (node, changed, set) in ChangedPlaces(body))
                if (!call.Span.Contains(node.Span) && !node.Span.Contains(call.Span) && RunsAfter(node, call, declared) && ReachOf(changed, set, from.Of, root) >= from.Level)
                {
                    int line = node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                    RefuseAt(call, id, copy + $"it misses the change on line {line} (`{Short(node)}`). {end}");
                    return;
                }
        }

        // What code that waits does with a list it is handed. Null for none.
        sealed class WaitingUse
        {
            public IMethodSymbol Method; // The one that waits: the method that has the parameter, or one it hands it to
            public bool ReadLate;        // Read after a wait
            public ExpressionSyntax Changed; // The place it changes
        }

        readonly Dictionary<ISymbol, WaitingUse> waitingUses = new Dictionary<ISymbol, WaitingUse>(SymbolEqualityComparer.Default);

        WaitingUse WaitingOf(IParameterSymbol parameter)
        {
            parameter = parameter.OriginalDefinition;
            if (parameter.RefKind != RefKind.None || !Shares(parameter.Type) || !(parameter.ContainingSymbol is IMethodSymbol method))
                return null;
            if (waitingUses.TryGetValue(parameter, out var known))
                return known;
            waitingUses[parameter] = null;
            // (A worker is handed values by what it is: Identity.Workers)
            if (IsWorker(method) || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax syntax))
                return null;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                var use = new WaitingUse { Method = method };
                var reads = syntax.Under<IdentifierNameSyntax>().Where(id => Same(model.GetSymbolInfo(id).Symbol, parameter) || model.GetSymbolInfo(id).Symbol is ILocalSymbol && IsShared(model.GetTypeInfo(id).Type) && Same(RootOf(id), parameter)).ToList();
                if (IsWaiting(method))
                {
                    var waits = syntax.Under<SyntaxNode>().Where(node => node is AwaitExpressionSyntax || node is YieldStatementSyntax && node.IsKind(SyntaxKind.YieldReturnStatement)).ToList();
                    use.ReadLate = reads.Any(read => waits.Any(wait => RunsAfter(read, wait, null) && !OnceBefore(read, wait) || GoneThrough(read, wait)));
                    use.Changed = HandedChange(parameter);
                }
                // ...and what one it hands it on to does: `void Fire(List<int> at) => StartCoroutine(Volley(at));`
                foreach (var argument in reads.Select(read => read.Parent).OfType<ArgumentSyntax>())
                    if (argument.Parent?.Parent is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol next && ParameterOf(argument, next) is IParameterSymbol handed && WaitingOf(handed) is WaitingUse on)
                    {
                        use.ReadLate |= on.ReadLate;
                        if (!IsWaiting(method))
                            use.Method = on.Method;
                    }
                return waitingUses[parameter] = use.ReadLate || use.Changed != null ? use : null;
            }
            finally
            {
                model = saved;
            }
        }

        // `foreach (int n in at) yield return null;`: what is gone through is worked out once, before the loop's waits
        static bool OnceBefore(SyntaxNode read, SyntaxNode wait) =>
            read.Ancestors().OfType<ForEachStatementSyntax>().FirstOrDefault(loop => loop.Expression.Span.Contains(read.Span)) is ForEachStatementSyntax each
            && each.Statement.Span.Contains(wait.Span) && !each.Ancestors().Any(loop => IsLoop(loop));

        // ...and an array gone through shows what changes meanwhile, where a list changed meanwhile is an exception in C#
        bool GoneThrough(SyntaxNode read, SyntaxNode wait) =>
            wait.Ancestors().OfType<ForEachStatementSyntax>().Any(each => Strip(each.Expression) == read && model.GetTypeInfo(each.Expression).Type is IArrayTypeSymbol);
    }
}
