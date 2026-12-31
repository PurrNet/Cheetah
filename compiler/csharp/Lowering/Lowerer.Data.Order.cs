// What a line has worked out, and then changes by what it works out after it:
//
//     bag[0].count = Spend();      // Spend() takes the first one out
//     Add(bag[0], Spend());        // Spend() changes the first one
//     Total(scores)                // Total(List<int> of) adds to `scores`, and then reads `of`
//
// C# has the object, or the list, from before the call. The simulation looks where it is once the calls of the line have
// run, and hands on a copy from before them. Refused where the two may differ, with the call to make first.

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
        void WorkedOutAfter(SyntaxNode body)
        {
            List<DataEvent> events = null;
            foreach (var node in body.DescendantNodes())
                switch (node)
                {
                    case AssignmentExpressionSyntax a when Runs(a.Right) && Strip(a.Left) is MemberAccessExpressionSyntax or ElementAccessExpressionSyntax && TakePlan(a)?.Refused == null: // (Said there)
                        MovedAfter(OnOf(Strip(a.Left)), new[] { a.Right }, events ??= DataEvents(body));
                        break;
                    case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        var given = call.ArgumentList.Arguments.Select(argument => argument.Expression).ToList();
                        if (given.Any(Runs) && TakePlan(call)?.Refused == null)
                        {
                            events ??= DataEvents(body);
                            var on = method.IsStatic && method.ReducedFrom == null ? null : (call.Expression as MemberAccessExpressionSyntax)?.Expression;
                            if (on != null && !MovedAfter(on, given, events) && !IsPlace(Strip(on)))
                                ChangedAfter(on, given, method, events);
                            HandedAfter(call.ArgumentList, method, events);
                        }
                        ChangedWhereHanded(call, method);
                        break;
                    case BaseObjectCreationExpressionSyntax made when made.ArgumentList != null && made.ArgumentList.Arguments.Any(argument => Runs(argument.Expression)) && model.GetSymbolInfo(made).Symbol is IMethodSymbol constructor:
                        HandedAfter(made.ArgumentList, constructor, events ??= DataEvents(body));
                        break;
                }
        }

        static bool Runs(ExpressionSyntax e) => e.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).Any(n => n is InvocationExpressionSyntax);

        static ExpressionSyntax OnOf(ExpressionSyntax place) => place is MemberAccessExpressionSyntax field ? field.Expression : ((ElementAccessExpressionSyntax)place).Expression;

        // What may put another where `on` is, or take it away, in what is worked out after it.
        bool MovedAfter(ExpressionSyntax on, IReadOnlyList<ExpressionSyntax> after, List<DataEvent> events)
        {
            on = Strip(on);
            if (!Chain(on).Any(part => model.GetTypeInfo(part).Type is ITypeSymbol of && (IsShared(of) || IsDataClass(of))) || on is ThisExpressionSyntax)
                return false;
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(on, holders, new HashSet<ISymbol>(SymbolEqualityComparer.Default), ref worked);
            // (A list added to or taken from is the same list)
            var list = IsShared(model.GetTypeInfo(on).Type) ? model.GetSymbolInfo(on).Symbol : null;
            if (list != null)
                holders.Remove(list);
            var none = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            bool names(SyntaxNode n) => n is SimpleNameSyntax && model.GetSymbolInfo(n).Symbol is ISymbol named && holders.Contains(named);
            bool replaces(SyntaxNode n) => list is IFieldSymbol or IPropertySymbol && n is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Same(model.GetSymbolInfo(Strip(set.Left)).Symbol, list);
            foreach (var ran in events)
            {
                if (!(ran.Node is ExpressionSyntax call) || !after.Any(e => e.Span.Contains(call.Span)) || !(ran.Reaches || ran.Calls != null))
                    continue;
                if (MayMove(ran, holders, none, none, reachable: ran.Calls == null || RunsThrough(ran.Calls, names, null) != null) || ran.Calls != null && RunsThrough(ran.Calls, replaces, null) != null)
                {
                    var whole = OutOfLambdas(call, after.First(e => e.Span.Contains(call.Span)));
                    RefuseAt(call, "PCS0536", $"`{Brief(whole)}` can move `{Brief(on)}` while this statement uses it. " + CallFirst(whole));
                    return true;
                }
            }
            return false;
        }

        // Whether what an `in` parameter is handed, `row[0]` or `unit.hp`, may have another array or object where `row` or
        // `unit` is before the parameter is read: C# goes on reading the old one, so what it is handed is a copy
        bool LeftBefore(ArgumentSyntax given, IMethodSymbol method)
        {
            var holders = Chain(Strip(given.Expression)).Skip(1).Where(part => model.GetTypeInfo(part).Type is ITypeSymbol of && (of is IArrayTypeSymbol || IsDataClass(of)))
                .Select(part => (Of: model.GetSymbolInfo(part is ElementAccessExpressionSyntax element ? Strip(element.Expression) : part).Symbol, Element: part is ElementAccessExpressionSyntax)).Where(h => h.Of != null).ToList();
            if (holders.Count == 0)
                return false;
            bool put(ExpressionSyntax into) => Strip(into) is var to && (to is TupleExpressionSyntax all ? all.Arguments.Any(a => put(a.Expression))
                : model.GetSymbolInfo(to is ElementAccessExpressionSyntax element ? Strip(element.Expression) : to).Symbol is ISymbol named && holders.Any(h => h.Element == to is ElementAccessExpressionSyntax && Same(h.Of, named)));
            bool puts(SyntaxNode n) => n is AssignmentExpressionSyntax { Parent: not InitializerExpressionSyntax } set ? put(set.Left)
                : n is ArgumentSyntax handed && (handed.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || handed.RefKindKeyword.IsKind(SyntaxKind.OutKeyword)) && put(handed.Expression);
            var after = ((BaseArgumentListSyntax)given.Parent).Arguments.SkipWhile(a => a != given).Skip(1).SelectMany(a => a.DescendantNodesAndSelf());
            return after.Any(n => puts(n) || model.GetSymbolInfo(n).Symbol is IMethodSymbol called && RunsThrough(called, puts, null) != null) || RunsThrough(method, puts, null) != null;
        }

        // The part of `within` that a line before it can work out: `scores.Sum(s => Swap(s))` for the `Swap(s)` in it.
        static ExpressionSyntax OutOfLambdas(ExpressionSyntax call, ExpressionSyntax within) =>
            call.Ancestors().TakeWhile(n => within.Span.Contains(n.Span)).OfType<AnonymousFunctionExpressionSyntax>().LastOrDefault()?.Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault(n => within.Span.Contains(n.Span)) ?? call;

        static string CallFirst(ExpressionSyntax call) => call is InvocationExpressionSyntax ? $"Put it on its own line first, `var kept = {Short(call)};`, and use `kept` here." : "Read it into a local first.";

        // The objects a call is handed as copies, changed by what is worked out after them. (Its lists: HandedBefore)
        void HandedAfter(ArgumentListSyntax arguments, IMethodSymbol method, List<DataEvent> events)
        {
            for (int i = 0; i + 1 < arguments.Arguments.Count; i++)
                if (arguments.Arguments[i] is var argument && argument.RefKindKeyword.IsKind(SyntaxKind.None))
                {
                    var after = arguments.Arguments.Skip(i + 1).Select(a => a.Expression).ToList();
                    if (!after.Any(Runs) || !IsChanged(model.GetTypeInfo(argument.Expression).Type))
                        continue;
                    if (DataArgumentChanged(argument) ? MovedAfter(argument.Expression, after, events) : ChangedAfter(argument.Expression, after, method, events))
                        return;
                }
        }

        bool ChangedAfter(ExpressionSyntax copy, IReadOnlyList<ExpressionSyntax> after, IMethodSymbol method, List<DataEvent> events)
        {
            if (!(model.GetTypeInfo(copy).Type is INamedTypeSymbol type) || !IsChanged(type) || IsMade(copy))
                return false;
            foreach (var ran in events)
                if (ran.Node is ExpressionSyntax call && after.Any(e => e.Span.Contains(call.Span)) && MayChange(ran, type.OriginalDefinition)
                    && !(KnownOf(ran) is DataEvent known && known.Fields.Count > 0 && !ReadsAny(method, known.Fields)))
                {
                    RefuseAt(call, "PCS0528", $"`{Short(call)}` can change `{Short(copy)}`, and `{NameSaid(method)}` would get it from before that. Put it on its own line first: `var kept = {Short(call)};`, and pass `kept`.");
                    return true;
                }
            return false;
        }

        // Whether a method of the game's, with all it calls, may read one of these fields.
        bool ReadsAny(IMethodSymbol method, IEnumerable<ISymbol> fields)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            return method.DeclaringSyntaxReferences.Length == 0 || RunsThrough(method, n => n is SimpleNameSyntax && model.GetSymbolInfo(n).Symbol is ISymbol named && fields.Contains(named.OriginalDefinition, SymbolEqualityComparer.Default), method.DeclaringSyntaxReferences[0].GetSyntax()) != null;
        }

        // A collection of a field's, handed to a method that changes the field's and then reads what it was handed: a copy.
        void ChangedWhereHanded(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var declared = (method.ReducedFrom ?? method).OriginalDefinition;
            if (!(declared.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode code) || !declared.Parameters.Any(p => IsShared(p.Type)))
                return;
            var handed = call.ArgumentList.Arguments.Select(a => (a.Expression, To: a.RefKindKeyword.IsKind(SyntaxKind.None) ? ParameterOf(a) : null)).ToList();
            if (method.ReducedFrom != null && call.Expression is MemberAccessExpressionSyntax on)
                handed.Add((on.Expression, declared.Parameters[0]));
            foreach (var (given, to) in handed)
            {
                if (to == null || !IsShared(to.Type) || !(model.GetSymbolInfo(Strip(given)).Symbol is ISymbol list) || !(list is IFieldSymbol || list is IPropertySymbol))
                    continue;
                if (CollectionParameterChanged(to))
                {
                    // (It is handed the place itself, which has another list from there on)
                    if (UsedAfter(code, to, () => code.DescendantNodes().OfType<AssignmentExpressionSyntax>().Where(set => ReplacesWithout(set, list, to)).Cast<SyntaxNode>()
                        .Concat(CallsIn(code).Where(c => RunsThrough((IMethodSymbol)model.GetSymbolInfo(c).Symbol, n => n is AssignmentExpressionSyntax set && ReplacesWithout(set, list, to), null) != null))) is SyntaxNode moved)
                    {
                        RefuseAt(given, "PCS0528", $"`{NameSaid(method)}` puts another {CollectionKind(to.Type)} in `{Short(given)}` (`{Brief(moved)}`) before it uses `{to.Name}`, which still has the old one in C#, and the new one in simulated code. Finish using `{to.Name}` before that, or hand it a copy: `{CopyOf(to.Type, given.ToString())}`.");
                        return;
                    }
                    continue;
                }
                ISymbol kept = null;
                if ((ChangedThenRead(code, list, to) ?? KeptThenChanged(code, list, to, out kept)) is not SyntaxNode change)
                    continue;
                RefuseAt(given, "PCS0528", $"`{NameSaid(method)}` {(kept != null ? $"puts `{Short(given)}` in `{kept.Name}` and changes it there" : $"changes `{Short(given)}`")} (`{Brief(change)}`) before it reads `{to.Name}`, which is a copy of it in simulated code. Read what it needs from `{to.Name}` first, or read `{kept?.Name ?? Short(given)}` there instead.");
                return;
            }
        }

        // What in a method changes the collection `list` before the method reads its parameter `to`.
        SyntaxNode ChangedThenRead(SyntaxNode code, ISymbol list, IParameterSymbol to)
            => UsedAfter(code, to, () => CollectionChanges(code, list).Concat(CallsIn(code).Where(c => CollectionChangedIn(model.GetSymbolInfo(c).Symbol.DeclaringSyntaxReferences[0].GetSyntax(), list, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))));

        // The same of what it gave that collection to: `last = hand; hand = new List<int>(); last.Add(card);`
        SyntaxNode KeptThenChanged(SyntaxNode code, ISymbol list, IParameterSymbol to, out ISymbol kept)
        {
            var saved = model;
            model = ModelOf(code);
            try
            {
                foreach (var stored in StoredOnce(code))
                    if (stored.At.Of != null && stored.Least == 0 && model.GetSymbolInfo(Strip(stored.Value)).Symbol is ISymbol from && (Same(from, list) || Same(from, to)) && ChangedThenRead(code, kept = stored.At.Of, to) is SyntaxNode change)
                        return change;
                kept = null;
                return null;
            }
            finally
            {
                model = saved;
            }
        }

        // `hand = new List<int>()`, where what is put there isn't what the parameter `to` has
        bool ReplacesWithout(AssignmentExpressionSyntax set, ISymbol list, IParameterSymbol to)
            => set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Same(model.GetSymbolInfo(Strip(set.Left)).Symbol, list) && !Same(model.GetSymbolInfo(Strip(set.Right)).Symbol?.OriginalDefinition, to);

        IEnumerable<InvocationExpressionSyntax> CallsIn(SyntaxNode code) => code.DescendantNodes().OfType<InvocationExpressionSyntax>().Where(c => model.GetSymbolInfo(c).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } });

        // The first of `changes` in a method after which it may use its parameter `to`.
        SyntaxNode UsedAfter(SyntaxNode code, IParameterSymbol to, Func<IEnumerable<SyntaxNode>> changes)
        {
            var saved = model;
            model = ModelOf(code);
            try
            {
                var reads = code.DescendantNodes().OfType<IdentifierNameSyntax>().Where(name => name.Identifier.ValueText == to.Name && Same(model.GetSymbolInfo(name).Symbol?.OriginalDefinition, to)).ToList();
                return reads.Count == 0 ? null : changes().FirstOrDefault(change => reads.Any(read => MayComeBefore(change, null, read)));
            }
            finally
            {
                model = saved;
            }
        }
    }
}
