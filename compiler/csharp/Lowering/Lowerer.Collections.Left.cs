// A local that has a list its place gave up:
//
//     var old = hand; hand = new List<int>();
//
// `old` is the old list from then on, and here a copy of it (CopiedBefore). It is C#'s own answer while nothing else has
// that list or what is in it: `last = old;`, `last = hand;` before the place gave it up, or `hand = hand.Where(...).ToList();`,
// which has the same objects. What tells the two apart is refused.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The line that shows a copied local isn't the one list, as it is refused. Null where none does. `given`: what puts
        // another list in the local's place.
        bool CopyTold(MemberDeclarationSyntax scope, VariableDeclaratorSyntax v, ILocalSymbol local, ExpressionSyntax place, AssignmentExpressionSyntax given, List<IdentifierNameSyntax> uses)
        {
            var objects = DataIn(local.Type).Where(IsChanged).ToList();
            bool usedAfter(SyntaxNode node, SyntaxNode since) => uses.Any(use => MayComeBefore(node, since, use) || node.Span.Contains(use.Span) && node.SpanStart > since.SpanStart);
            // A line after `since` that changes one of the list's objects, which both have
            SyntaxNode objectChanged(SyntaxNode since) => objects.Count == 0 ? null
                : DataEvents(scope).FirstOrDefault(e => RunsAfter(e.Node, since, v) && objects.Any(type => MayChange(e, type)) && usedAfter(e.Node, since))?.Node;
            bool refused(SyntaxNode told, string other, SyntaxNode since)
            {
                if (told == null)
                    return false;
                string kind = CollectionKind(local.Type);
                int line(SyntaxNode node) => node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                RefuseAt(told, "PCS0402", objects.Count > 0 ? $"`{local.Name}` and `{other}` have the same `{objects[0].Name}` objects from line {line(since)} on. Simulated code would have copies in `{local.Name}`, and `{Short(told)}` changes one. Finish using `{local.Name}` before line {line(since)}."
                    : $"`{local.Name}` and `{other}` are one {kind} from line {line(since)} on. Simulated code would have two, and `{Short(told)}` changes one. Use `{other}` in place of `{local.Name}` after that line, or store a copy: `{CopyOf(local.Type, local.Name)}`.");
                return true;
            }
            var root = model.GetSymbolInfo(Strip(place)).Symbol;
            if (given.Right.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(name => Same(model.GetSymbolInfo(name).Symbol, root)) && refused(objectChanged(given), place.ToString(), given))
                return true;
            foreach (var (value, store, into, at, least) in StoredOnce(scope))
            {
                bool own = Strip(value) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local);
                if (store == given || at.Of == null || !(own || SamePlace(value, place) && store.SpanStart < given.SpanStart) || !RunsAfter(store, v, v))
                    continue;
                var changes = least > 0 ? Enumerable.Empty<SyntaxNode>()
                    : ChangedPlaces(scope).Where(change => change.Node != store && RunsAfter(change.Node, store, v) && (ReachOf(change.Place, change.Set, local) >= 0 || ReachOf(change.Place, change.Set, at.Of) >= at.Level && usedAfter(change.Node, store))).Select(change => change.Node)
                    .Concat(IsKeptOutside(at.Of) ? scope.Under<InvocationExpressionSyntax>().Where(call => RunsAfter(call, store, v) && model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } }
                        && CollectionChangedIn(call, at.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)) && usedAfter(call, store)) : Enumerable.Empty<SyntaxNode>());
                if (refused(changes.FirstOrDefault() ?? objectChanged(store), into?.ToString() ?? at.Of.Name, store))
                    return true;
            }
            return false;
        }

        // Whether a method called on this object takes something out of its list, or puts another list there, itself or by
        // what it calls on this object: `foreach (var item in items) { DropFirst(); Say(item.count); break; }`.
        bool MovesOwn(InvocationExpressionSyntax call, ISymbol list, HashSet<ISymbol> seen)
        {
            if (!(Strip(call.Expression) is IdentifierNameSyntax || call.Expression is MemberAccessExpressionSyntax { Expression: ThisExpressionSyntax _ }) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol { IsStatic: false, MethodKind: MethodKind.Ordinary } method)
                || !seen.Add(method) || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax body))
                return false;
            var saved = model;
            model = ModelOf(body);
            try
            {
                bool own(ExpressionSyntax place) => Unthis(Strip(place)) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, list);
                return body.Under<AssignmentExpressionSyntax>().Any(set => own(set.Left))
                    || body.Under<InvocationExpressionSyntax>().Any(inner => inner.Expression is MemberAccessExpressionSyntax on && own(on.Expression) && model.GetSymbolInfo(inner).Symbol is IMethodSymbol changing && Shifts(changing) || MovesOwn(inner, list, seen));
            }
            finally
            {
                model = saved;
            }
        }
    }
}
