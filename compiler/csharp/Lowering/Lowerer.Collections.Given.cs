// A loop over what a line picks or a method hands back: `foreach (int x in open ? doors : gates)`, `foreach (int x in Doors())`.
// C# goes over the array itself, whose later rounds read what the loop's own lines change in it. The simulation's loop goes over
// a copy made as it begins, so one whose lines change what it goes over is refused (PCS0403). Not where the change is made as the
// loop ends, nor where it is of another object's.

#nullable disable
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
        // A way: the names from a place out to whose it is, `doors`, `house`, `this` of `house.doors[i]`, each a symbol, an index
        // (`null` where it isn't written out), or this where the names before it are of an object, and the ones after say which.
        static readonly object OfObject = new object();

        // One run of a method, as the loop's lines come to it: the ways to its `this`, and to what it is handed
        sealed class RunOf
        {
            public List<List<object>> Self = new List<List<object>> { new List<object>() };
            public readonly Dictionary<ISymbol, List<List<object>>> Handed = new Dictionary<ISymbol, List<List<object>>>(SymbolEqualityComparer.Default);
            public int Depth;
        }

        void LoopsOverCopies(SyntaxNode body)
        {
            foreach (var loop in body.Under<CommonForEachStatementSyntax>())
                foreach (var begin in BegunWith(loop.Expression).Where(begin => !IsHeldFirst(begin, loop)))
                {
                    var parts = Chain(begin).ToList();
                    var from = parts[parts.Count - 1];
                    var type = model.GetTypeInfo(begin).Type;
                    // (`Nearest().doors` is the object's own)
                    if (!(from is InvocationExpressionSyntax || IsMadeThere(from)) || !IsShared(type) || parts.Any(part => IsIdentity(model.GetTypeInfo(part).Type)))
                        continue;
                    var over = Ways(begin, new RunOf());
                    if (over.Count == 0 || !(ChangesOver(loop.Statement, new RunOf(), over, type, new HashSet<string>()).FirstOrDefault(change => LoopEnds(change, loop) == null) is SyntaxNode change))
                        continue;
                    var kept = HandedBack(from, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
                    RefuseAt(change, "PCS0403", $"`{Short(from)}` gives a copy, so the loop misses the change `{Brief(change)}`. " + (!(from is InvocationExpressionSyntax) ? $"Loop over each {CollectionKind(type)} in an `if` of its own."
                        : kept.Count == 1 && parts.Count == 1 && ReceiverOf(from) == null && ModelOf(kept[0]).GetSymbolInfo(kept[0]).Symbol is IFieldSymbol ? $"Loop over `{kept[0]}` itself." : "Make it after the loop."));
                    break;
                }
        }

        // What a loop goes over that C# reads once, as it starts: the one it or its query begins with (`foes` of `foes.Where(...)`,
        // `byId` of `byId.Values`), and those joined to it (`more` of `foes.Concat(more)`)
        IEnumerable<ExpressionSyntax> BegunWith(ExpressionSyntax e)
        {
            ExpressionSyntax start(ExpressionSyntax of) => LoopStart(of) is var place && place is QueryExpressionSyntax query ? start(query.FromClause.Expression) : place;
            yield return start(e);
            foreach (var part in e.DescendantNodesAndSelf(at => !(at is LambdaExpressionSyntax)))
                if (part is JoinClauseSyntax join)
                    yield return start(join.InExpression);
                else if (part is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax } call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { ReducedFrom: { } } method && IsLinq(method))
                    foreach (var argument in call.ArgumentList.Arguments.Where(argument => IsShared(model.GetTypeInfo(argument.Expression).Type)))
                        yield return start(argument.Expression);
        }

        // Whether C# too has all of a loop's items before its first round: `Doors().ToList()`, `Doors().OrderBy(...)`
        static bool IsHeldFirst(ExpressionSyntax begin, CommonForEachStatementSyntax loop) =>
            begin.Ancestors().TakeWhile(a => a != loop).Any(a => a is OrderByClauseSyntax || a is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax } on
                && on.Name.Identifier.ValueText is "ToList" or "ToArray" or "ToHashSet" or "ToDictionary" or "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending" or "Reverse" or "GroupBy");

        // The lines of `scope` that change what a way of `over` leads to, by themselves or by the methods they call
        IEnumerable<SyntaxNode> ChangesOver(SyntaxNode scope, RunOf at, List<List<object>> over, ITypeSymbol type, HashSet<string> seen)
        {
            foreach (var (node, place, set) in ChangedPlaces(scope))
                if (!(IsHanded(place) && ParameterOf((ArgumentSyntax)place.Parent) is { ContainingSymbol: { DeclaringSyntaxReferences: { Length: > 0 } } }) // (Its lines are read, below)
                    && Ways(place, at).Any(way => over.Any(whole => IsWithin(way, whole, set, node, type))))
                    yield return node;
            foreach (var call in scope.Under<InvocationExpressionSyntax>())
                if (RunsBy(call, at).Any(run => seen.Add(KeyOf(run.Code, run.At)) && InFileOf(run.Code, () => ChangesOver(run.Code, run.At, over, type, seen).Any())))
                    yield return call;
        }

        // Whether a change at `way` is of an item of `whole`. (A list, and a map given one more, is over in C# by its own exception)
        bool IsWithin(List<object> way, List<object> whole, bool set, SyntaxNode change, ITypeSymbol type)
        {
            int more = way.Count - whole.Count;
            if (more < 0 || way.Take(more).Contains(OfObject) || !whole.Zip(way.Skip(more), (a, b) => a is ISymbol one ? b is ISymbol two && Same(one, two) : a == OfObject || b == OfObject ? a == b : a == null || b == null || !(b is ISymbol) && a.Equals(b)).All(same => same))
                return false;
            return more > 0 || !set && !IsCollection(type, "List") && !(change is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" or "TryAdd" } } } });
        }

        // The ways to each place `e` may be: none for a value of its own, and where that can't be told
        List<List<object>> Ways(ExpressionSyntax e, RunOf at)
        {
            e = ObjectOf(e);
            List<List<object>> on(object name, IEnumerable<List<object>> whose) => whose.Select(way => way.Prepend(name).ToList()).ToList();
            switch (e)
            {
                case ThisExpressionSyntax _:
                case BaseExpressionSyntax _:
                    return at.Self;
                case SwitchExpressionSyntax picked:
                    return picked.Arms.SelectMany(arm => Ways(arm.Expression, at)).ToList();
                case ConditionalExpressionSyntax _:
                case BinaryExpressionSyntax _:
                    return Either(e).Where(one => one != e).SelectMany(one => Ways(one, at)).ToList();
                case ElementAccessExpressionSyntax element:
                    var index = element.ArgumentList.Arguments.Count == 1 ? model.GetConstantValue(element.ArgumentList.Arguments[0].Expression) : default;
                    return on(index.HasValue ? index.Value : null, Ways(element.Expression, at));
                case InvocationExpressionSyntax call:
                    return RunsBy(call, at).SelectMany(run => InFileOf(run.Code, () => Returned(run.Code).SelectMany(given => Ways(given, run.At)).ToList())).ToList();
            }
            switch (model.GetSymbolInfo(e).Symbol)
            {
                case IParameterSymbol handed:
                    return at.Handed.TryGetValue(handed, out var given) ? given : new List<List<object>> { new List<object> { handed } };
                case ILocalSymbol local:
                    return !Reassigned(local) && BoundTo(local) is ExpressionSyntax bound && (NamesPlace(local) != null || IsIdentity(local.Type)) ? Ways(bound, at) : new List<List<object>> { new List<object> { local } };
                case ISymbol { IsStatic: true } kept and (IFieldSymbol or IPropertySymbol):
                    return new List<List<object>> { new List<object> { kept } };
                case ISymbol kept and (IFieldSymbol or IPropertySymbol):
                    var whose = e is MemberAccessExpressionSyntax member ? Ways(member.Expression, at) : at.Self;
                    if (e is MemberAccessExpressionSyntax { Expression: not (ThisExpressionSyntax or BaseExpressionSyntax) } of && IsIdentity(model.GetTypeInfo(of.Expression).Type))
                        whose = on(OfObject, whose);
                    // (`Doors => doors`)
                    return kept is IPropertySymbol property && !IsAutoProperty(property) && GetterOf(property) is SyntaxNode get && at.Depth < 8
                        ? InFileOf(get, () => Returned(get).SelectMany(one => Ways(one, new RunOf { Self = whose, Depth = at.Depth + 1 })).ToList()) : on(kept, whose);
            }
            return new List<List<object>>();
        }

        // Each code of the game's a call may run, with what it is run on
        IEnumerable<(SyntaxNode Code, RunOf At)> RunsBy(InvocationExpressionSyntax call, RunOf at)
        {
            if (at.Depth >= 8 || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol named) || IsGenerated(named))
                yield break;
            var method = (named.ReducedFrom ?? named).OriginalDefinition;
            var run = new RunOf { Depth = at.Depth + 1 };
            var receiver = ReceiverOf(call);
            if (!named.IsStatic && named.ReducedFrom == null)
                run.Self = receiver == null || Strip(receiver) is ThisExpressionSyntax or BaseExpressionSyntax ? at.Self
                    : IsIdentity(model.GetTypeInfo(receiver).Type) ? Ways(receiver, at).Select(way => way.Prepend(OfObject).ToList()).ToList() : Ways(receiver, at);
            else if (named.ReducedFrom != null && receiver != null)
                run.Handed[method.Parameters[0]] = Ways(receiver, at);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument) is IParameterSymbol parameter)
                    run.Handed[parameter] = Ways(argument.Expression, at);
            foreach (var one in (method.IsVirtual || method.IsAbstract || method.IsOverride) && !(Strip(receiver) is BaseExpressionSyntax) ? Overriders(method).Prepend(method) : new[] { method })
            {
                if (!(one.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode code))
                    continue;
                var its = run;
                if (!Same(one, method))
                {
                    its = new RunOf { Self = run.Self, Depth = run.Depth };
                    foreach (var pair in run.Handed)
                        its.Handed[one.Parameters[((IParameterSymbol)pair.Key).Ordinal]] = pair.Value;
                }
                yield return (code, its);
            }
        }

        // What a method is run on, told apart from its other runs
        static string KeyOf(SyntaxNode code, RunOf at)
        {
            string way(List<object> names) => string.Join(".", names.Select(name => name is ISymbol symbol ? symbol.ToDisplayString() : name == OfObject ? "->" : name?.ToString() ?? "?"));
            string all(List<List<object>> ways) => string.Join("|", ways.Select(way));
            return code.SyntaxTree.FilePath + ":" + code.SpanStart + " " + all(at.Self) + " " + string.Join(", ", at.Handed.Select(pair => pair.Key.Name + "=" + all(pair.Value)));
        }

        // `read`, with the names of the file `code` is in
        T InFileOf<T>(SyntaxNode code, Func<T> read)
        {
            var saved = model;
            model = ModelOf(code);
            try
            {
                return read();
            }
            finally
            {
                model = saved;
            }
        }
    }
}
