// One list with two names. In C# a list, a map, a set or an array is an object: a local given one is another name for it,
// and storing it in a second place stores the same one. The simulation keeps each in one place, so
//
//  - a local given a place (`var row = rows[i];`) is a name for it, written as the place where it is read. The place is
//    the one it was: an index that changes after is kept first, and a line that puts another list there is refused
//    (PCS0536), but where the local can be a copy made before it (`var old = waiting; waiting = new List<int>();`);
//  - one stored in a second place (`rows.Add(row)`, `new Bag { items = row }`) is a copy, refused where code after it can
//    tell it from the one it was (PCS0402, and PCS0401 for a struct that holds one). A copy nothing changes is fine;
//  - what a method hands back is a copy, and so is a struct out of a list: changing it changes nothing (PCS0403, PCS0401).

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
        // ---- A local that names a place ----

        // Whether an expression is a place that can be found again: not one in what a method of the game's hands back
        // or .NET's hands back (`Rows()[0]`, `rows.Where(...).ToList()[0]`), which would run once for each use.
        bool IsLastingPlace(ExpressionSyntax e) =>
            // (`Player.allPlayers` is a new list wherever it is read: Identity.Players)
            IsPlace(e) && PlayerLookupOf(model.GetSymbolInfo(Strip(e)).Symbol, out _) == PlayerLookup.None && !(Chain(e).Last() is InvocationExpressionSyntax);

        // The place a local of a list names, as it is written where the local is read. Null where it was refused, or where
        // the local is a copy (`copied`).
        string BorrowOf(VariableDeclaratorSyntax v, ILocalSymbol local, out bool copied)
        {
            copied = false;
            var place = v.Initializer.Value;
            var scope = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            var uses = scope.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == local.Name && id.SpanStart > v.Span.End && Same(model.GetSymbolInfo(id).Symbol, local)).ToList();
            var events = DataEvents(scope);
            bool Before(DataEvent e) => uses.Any(use => MayComeBefore(e.Node, v, use));
            var moving = GivenAnother(place, events).Where(Before).ToList();
            if (moving.Count > 0)
            {
                if (CopiedBefore(v, local, place, moving, events, out var given))
                {
                    if (CopyTold(scope, v, local, place, given, uses)) // (Lowerer.Collections.Left.cs)
                        return null;
                    copied = true;
                    return null;
                }
                var moved = moving[0];
                int line = moved.Node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                RefuseAt(uses.First(use => MayComeBefore(moved.Node, v, use)), "PCS0536", $"Line {line} can put another {CollectionKind(local.Type)} in `{place}`, which `{local.Name}` refers to. "
                    + $"Finish using `{local.Name}` before that line, or keep a copy: `var {local.Name} = {CopyOf(local.Type, place.ToString())};`");
                return null;
            }
            // An index that is another number by the time the local is read is kept in a local of its own
            bool Steady(ExpressionSyntax index)
            {
                if (model.GetConstantValue(index).HasValue)
                    return true;
                if (!IsPlainIndex(index) || !Calm(index))
                    return false;
                var counts = new HashSet<ISymbol>(index.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Select(name => model.GetSymbolInfo(name).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);
                var lengths = new HashSet<ISymbol>(LengthsRead(place), SymbolEqualityComparer.Default);
                bool set = counts.Any(s => IsKeptOutside(s) && dataSet.Contains(s));
                return !events.Any(e => (KnownOf(e) is not DataEvent known ? set : known.Whole.Any(s => counts.Contains(s) || lengths.Contains(s)) || known.Grown.Any(lengths.Contains)) && Before(e));
            }
            var hoisted = new List<string>();
            string text = KeptIndexes(place, Steady, local.Name, hoisted);
            if (hoisted.Count > 0 && ahead == null || text == null)
            {
                RefuseAt(place, "PCS0536", $"The index in `{place}` can change while `{local.Name}` is used. Store it in a local on the line before, and use that: `{place.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().First().Expression}[index]`.");
                return null;
            }
            ahead?.AddRange(hoisted);
            return text;
        }

        // What may put another list in a place. `ofIdentity`: in one of the object it is found by at first, which a loop
        // keeps: `other = null` gives `other.items` no other list then.
        List<DataEvent> GivenAnother(ExpressionSyntax place, List<DataEvent> events, bool ofIdentity = false)
        {
            var held = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var indexed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            HeldThrough(place, held, indexed, ofIdentity);
            StudyData();
            bool reachable = held.Any(s => IsKeptOutside(s) && dataReplaced.Contains(s)) || indexed.Any(s => IsKeptOutside(s) && dataMoved.Contains(s));
            return events.Where(e => KnownOf(e) is not DataEvent known ? reachable : known.Replaced.Any(held.Contains) || known.Whole.Any(indexed.Contains)).ToList();
        }

        // The place's text, with each index that isn't steady kept in a local of its own first. Null where a part of it
        // around such an index has no place in the simulation's language.
        string KeptIndexes(ExpressionSyntax place, Func<ExpressionSyntax, bool> steady, string name, List<string> hoisted)
        {
            bool Changing(ExpressionSyntax e) => e.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().Any(el => el.ArgumentList.Arguments.Any(a => !steady(a.Expression)));
            place = Strip(place);
            if (!Changing(place))
                return Expression(place);
            switch (place)
            {
                case ElementAccessExpressionSyntax el when el.ArgumentList.Arguments.Count == 1:
                    string on = KeptIndexes(el.Expression, steady, name, hoisted);
                    if (on == null)
                        return null;
                    var index = el.ArgumentList.Arguments[0].Expression;
                    if (steady(index))
                        return on + "[" + Expression(index) + "]";
                    string kept = FormLocal(index, name + "Index");
                    string counted = index is PrefixUnaryExpressionSyntax back && back.IsKind(SyntaxKind.IndexExpression) ? CountedBack(on + ".count", back.Operand) : Expression(index);
                    hoisted.Add("var " + kept + " = " + counted + ";");
                    return on + "[" + kept + "]";
                case MemberAccessExpressionSyntax m when model.GetSymbolInfo(m).Symbol is IFieldSymbol { IsStatic: false } f && f.DeclaringSyntaxReferences.Length > 0 && !IsIdentity(f.ContainingType):
                    return KeptIndexes(m.Expression, steady, name, hoisted) is string owner ? owner + "." + f.Name : null;
            }
            return null;
        }

        static bool IsKeptOutside(ISymbol s) => !(s is ILocalSymbol) && !(s is IParameterSymbol);

        // What an event changes, with all it runs; null where that can't be told
        DataEvent KnownOf(DataEvent e) => e.Reaches || e.Calls != null ? RunsOf(e.Calls) : e;

        // The names a place is reached through, by the places its locals name; and those of them it is an element of.
        void HeldThrough(ExpressionSyntax place, HashSet<ISymbol> held, HashSet<ISymbol> indexed, bool ofIdentity = false)
        {
            bool element = false;
            foreach (var part in ChainThrough(place))
            {
                if (ofIdentity && IsIdentity(model.GetTypeInfo(part).Type))
                    break;
                if (part is ElementAccessExpressionSyntax)
                {
                    element = true;
                    continue;
                }
                if (model.GetSymbolInfo(part).Symbol is ISymbol symbol && (symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is ILocalSymbol || symbol is IParameterSymbol))
                {
                    held.Add(symbol);
                    if (element)
                        indexed.Add(symbol);
                }
                element = false;
            }
        }

        // A place's parts, and on through the place its local names: `row[0]`, `row`, `rows[i]`, `rows`.
        IEnumerable<ExpressionSyntax> ChainThrough(ExpressionSyntax place)
        {
            for (int guard = 0; guard < 16; guard++)
            {
                ExpressionSyntax last = null;
                foreach (var part in Chain(place))
                    yield return last = part;
                if (!(last is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && NamesPlace(local) is ExpressionSyntax under) || Reassigned(local))
                    yield break;
                place = under;
            }
        }

        // `var old = waiting; waiting = new List<int>();`: the place is given another list by a line beside the local's own,
        // and neither is changed before it. The local is the old one from then on, which a copy is.
        bool CopiedBefore(VariableDeclaratorSyntax v, ILocalSymbol local, ExpressionSyntax place, List<DataEvent> moving, List<DataEvent> events, out AssignmentExpressionSyntax given)
        {
            given = null;
            if (!(v.Parent?.Parent is LocalDeclarationStatementSyntax declared) || !(declared.Parent is BlockSyntax block))
                return false;
            var first = moving.OrderBy(e => e.Node.SpanStart).First();
            if (!(first.Node is AssignmentExpressionSyntax { Parent: ExpressionStatementSyntax line } set) || line.Parent != block || line.SpanStart < declared.Span.End || !SamePlace(set.Left, place))
                return false;
            given = set;
            var changed = new HashSet<ISymbol>(ChainThrough(place).Select(part => model.GetSymbolInfo(part).Symbol).Where(s => s != null), SymbolEqualityComparer.Default) { local };
            return !events.Any(e => e != first && e.Node.SpanStart >= declared.Span.End && e.Node.SpanStart < line.Span.End
                && (KnownOf(e) is not DataEvent known || known.Whole.Concat(known.Grown).Any(changed.Contains) || e.Through.Any(changed.Contains)));
        }

        // ---- What a line changes in place ----

        // A list, a map, a set, a queue, a stack or an array, or a struct that holds one.
        static bool Shares(ITypeSymbol type, int depth = 0) =>
            IsShared(type) || depth < 4 && type is INamedTypeSymbol { TypeKind: TypeKind.Struct } made && made.DeclaringSyntaxReferences.Length > 0
                && made.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && Shares(f.Type, depth + 1));

        // Each place some code changes, and whether it is given another value (`xs = other`, `xs[0] = 1`) or changed as it
        // is (`xs.Add(1)`, `Fill(xs)`).
        IEnumerable<(SyntaxNode Node, ExpressionSyntax Place, bool Set)> ChangedPlaces(SyntaxNode scope)
        {
            foreach (var target in Writes(scope))
                yield return (Writing(target), target, !IsHanded(target));
            foreach (var call in scope.Under<InvocationExpressionSyntax>())
                if (call.Expression is MemberAccessExpressionSyntax on && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, on.Expression))
                    yield return (call, on.Expression, false);
        }

        // A value kept in `Of`, or `Level` elements into it: `rows[0]` is one into `rows`.
        (ISymbol Of, int Level) KeptAt(ExpressionSyntax place)
        {
            int level = 0;
            foreach (var part in ChainThrough(place))
            {
                if (!(part is ElementAccessExpressionSyntax))
                    return (model.GetSymbolInfo(part).Symbol, level);
                level++;
            }
            return default;
        }

        // The first line after `from` that changes the collection kept at a place, or one in it, before one of the uses.
        SyntaxNode ChangedIn(SyntaxNode scope, SyntaxNode from, (ISymbol Of, int Level) at, List<IdentifierNameSyntax> uses)
        {
            if (at.Of == null)
                return null;
            bool before(SyntaxNode node) => node.SpanStart >= from.Span.End && uses.Any(use => MayComeBefore(node, from, use));
            if (ChangedPlaces(scope).FirstOrDefault(change => ReachOf(change.Place, change.Set, at.Of) >= at.Level && before(change.Node)).Node is SyntaxNode here)
                return here;
            return !IsKeptOutside(at.Of) || ReachAnywhere(at.Of) < at.Level ? null
                : scope.Under<InvocationExpressionSyntax>().FirstOrDefault(call => model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } && before(call) && CollectionChangedIn(call, at.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)));
        }

        // How deep in `symbol` a change of `place` reaches a list that is shared: -1 where it reaches none. (A list given
        // whole to the place is another list, which changes none.)
        int ReachOf(ExpressionSyntax place, bool set, ISymbol symbol, ISymbol root = null)
        {
            int at = 0, list = -1;
            var parts = ChainThrough(place).ToList();
            foreach (var part in parts)
            {
                if (list < 0 && at >= (set ? 1 : 0) && IsShared(model.GetTypeInfo(part).Type))
                    list = at;
                if (list >= 0 && !(part is ElementAccessExpressionSyntax) && Same(model.GetSymbolInfo(part).Symbol, symbol)
                    && (root == null || Same(model.GetSymbolInfo(parts[parts.Count - 1]).Symbol, root)))
                    return at - list + HandedReach(place);
                at++;
            }
            return -1;
        }

        readonly Dictionary<ISymbol, int> handedReach = new Dictionary<ISymbol, int>(SymbolEqualityComparer.Default);

        // How deep in a list it is handed a method of the game's changes one: `Fill(bags)`, whose `bags[0].items.Add(1)`
        // is two into it. None where the place isn't handed.
        int HandedReach(ExpressionSyntax place)
        {
            if (!IsHanded(place) || !(ParameterOf((ArgumentSyntax)place.Parent) is IParameterSymbol parameter))
                return 0;
            if (handedReach.TryGetValue(parameter, out int known))
                return known;
            handedReach[parameter] = 0;
            if (!(parameter.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax))
                return 0;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                return handedReach[parameter] = ChangedPlaces(syntax).Select(change => ReachOf(change.Place, change.Set, parameter)).DefaultIfEmpty(0).Max(reach => Math.Max(reach, 0));
            }
            finally
            {
                model = saved;
            }
        }

        Dictionary<ISymbol, int> sharedReach; // How deep any line of the simulation's changes a list in each field

        int ReachAnywhere(ISymbol symbol)
        {
            if (symbol == null)
                return -1;
            if (basis != null && heard.Count == 0)
                return basis.ReachAnywhere(symbol);
            if (sharedReach == null)
            {
                sharedReach = new Dictionary<ISymbol, int>(SymbolEqualityComparer.Default);
                var saved = model;
                foreach (var tree in GameTrees())
                {
                    model = ModelOf(tree);
                    foreach (var member in CodeOf(tree).Where(member => MayWrite(member) && (!(member is MethodDeclarationSyntax method) || MethodMay(method))))
                        foreach (var (_, place, set) in ChangedPlaces(member))
                            foreach (var symbolOf in ChainThrough(place).Where(part => !(part is ElementAccessExpressionSyntax)).Select(part => model.GetSymbolInfo(part).Symbol).Where(s => s is IFieldSymbol || s is IPropertySymbol).ToList())
                                if (ReachOf(place, set, symbolOf) is var reach && reach > (sharedReach.TryGetValue(symbolOf, out int known) ? known : -1))
                                    sharedReach[symbolOf.OriginalDefinition] = reach;
                }
                model = saved;
            }
            return sharedReach.TryGetValue(symbol.OriginalDefinition, out int most) ? most : -1;
        }

        // ---- One stored in a second place ----

        // The values a body stores where C# would have two places share a list, each with where it goes (null: not known).
        // `Least`: how far into the value what is stored is, one where only its elements are (`kept.AddRange(bags)`).
        IEnumerable<(ExpressionSyntax Value, SyntaxNode Store, ExpressionSyntax Into, (ISymbol Of, int Level) At, int Least)> SharedStored(SyntaxNode body)
        {
            foreach (var argument in body.Under<ArgumentSyntax>())
            {
                var type = model.GetTypeInfo(argument.Expression).Type;
                if (!Shares(type) && !Shares(Within(type, 1)) || !argument.RefKindKeyword.IsKind(SyntaxKind.None))
                    continue;
                var made = argument.Parent?.Parent;
                if (!(made is ExpressionSyntax) || !(model.GetSymbolInfo(made).Symbol is IMethodSymbol method))
                    continue;
                if (made is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } && IsShared(method.ContainingType)
                    && method.Name is "Add" or "Insert" or "TryAdd" or "Enqueue" or "Push")
                    yield return (argument.Expression, made, on.Expression, Deeper(KeptAt(on.Expression)), 0);
                else if (method.Name is "AddRange" or "InsertRange" && IsShared(method.ContainingType) && made is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax many })
                    yield return (argument.Expression, made, many.Expression, KeptAt(many.Expression), 1);
                else if (method.DeclaringSyntaxReferences.Length > 0 && ParameterOf(argument, method) is IParameterSymbol given)
                    foreach (var kept in StoredIn(given.OriginalDefinition))
                        yield return (argument.Expression, made, null, kept.At, kept.Least);
            }
            foreach (var set in body.Under<AssignmentExpressionSyntax>())
                if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Shares(model.GetTypeInfo(set.Right).Type))
                    yield return (set.Right, set, set.Parent is InitializerExpressionSyntax ? null : set.Left,
                        set.Parent is InitializerExpressionSyntax made ? set.Left is ImplicitElementAccessSyntax ? Deeper(GoesTo(made)) : (model.GetSymbolInfo(set.Left).Symbol, 0) : KeptAt(set.Left), 0);
            foreach (var list in body.Under<InitializerExpressionSyntax>())
                if (!list.IsKind(SyntaxKind.ObjectInitializerExpression))
                    foreach (var value in list.Expressions)
                        if (!(value is AssignmentExpressionSyntax) && !(value is InitializerExpressionSyntax) && Shares(model.GetTypeInfo(value).Type))
                            yield return (value, value, null, Deeper(GoesTo(list.IsKind(SyntaxKind.ComplexElementInitializerExpression) && list.Parent is InitializerExpressionSyntax whole ? whole : list)), 0);
            // (A local of a list that is a place is another name for it, no copy: BorrowOf)
            foreach (var v in body.Under<VariableDeclaratorSyntax>())
                if (v.Initializer != null && model.GetDeclaredSymbol(v) is ILocalSymbol local && !local.IsRef && Shares(local.Type) && !(IsShared(local.Type) && IsLastingPlace(Strip(v.Initializer.Value))))
                    yield return (v.Initializer.Value, v, null, (local, 0), 0);
        }

        static (ISymbol Of, int Level) Deeper((ISymbol Of, int Level) at) => (at.Of, at.Level + 1);

        // Where a list being made goes: the local, the field or the list it is stored in.
        (ISymbol Of, int Level) GoesTo(InitializerExpressionSyntax list)
        {
            SyntaxNode made = list.Parent is ExpressionSyntax creation && !(creation is InitializerExpressionSyntax) ? creation : list;
            while (made.Parent is ParenthesizedExpressionSyntax || made.Parent is CastExpressionSyntax)
                made = made.Parent;
            switch (made.Parent)
            {
                case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax v }:
                    return (model.GetDeclaredSymbol(v), 0);
                case AssignmentExpressionSyntax set when set.Right == made && set.Parent is InitializerExpressionSyntax outer:
                    return set.Left is ImplicitElementAccessSyntax ? Deeper(GoesTo(outer)) : (model.GetSymbolInfo(set.Left).Symbol, 0);
                case AssignmentExpressionSyntax set when set.Right == made:
                    return KeptAt(set.Left);
                case InitializerExpressionSyntax outer:
                    return Deeper(GoesTo(outer));
                case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call } } when model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsShared(method.ContainingType):
                    return Deeper(KeptAt(on.Expression));
            }
            return default;
        }

        // What a body stores, asked of the body whole
        List<(ExpressionSyntax Value, SyntaxNode Store, ExpressionSyntax Into, (ISymbol Of, int Level) At, int Least)> StoredOnce(SyntaxNode body)
        {
            if (!storedOnce.TryGetValue(body, out var stored))
                storedOnce[body] = stored = SharedStored(body).ToList();
            return stored;
        }

        readonly Dictionary<SyntaxNode, List<(ExpressionSyntax Value, SyntaxNode Store, ExpressionSyntax Into, (ISymbol Of, int Level) At, int Least)>> storedOnce = new();

        readonly Dictionary<ISymbol, List<((ISymbol Of, int Level) At, int Least)>> storedIn = new(SymbolEqualityComparer.Default);

        // Where a method of the game's, or a constructor, stores a list it is handed, or what is `Least` elements into it:
        // nothing where it only reads it.
        List<((ISymbol Of, int Level) At, int Least)> StoredIn(IParameterSymbol parameter)
        {
            if (storedIn.TryGetValue(parameter, out var known))
                return known;
            var kept = storedIn[parameter] = new();
            if (!(parameter.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax))
                return kept;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                foreach (var stored in SharedStored(syntax).Where(stored => stored.At.Of != null && IsKeptOutside(stored.At.Of)).ToList())
                    foreach (var link in HeldFrom(stored.Value).Select(link => link.Deep(stored.Least)).Where(link => Same(link.Of, parameter)))
                        if (!kept.Any(known => Same(known.At.Of, stored.At.Of) && known.Least == link.Level))
                            kept.Add(((stored.At.Of, stored.At.Level + link.Depth - link.Level), link.Level));
            }
            finally
            {
                model = saved;
            }
            return kept;
        }

        // The stores of a body whose two places C# would have share a list, where code after it can tell.
        void SharedStores(SyntaxNode body)
        {
            foreach (var (value, store, into, at, least) in SharedStored(body).ToList())
            {
                var place = Strip(value);
                bool whole = least == 0 && IsLastingPlace(place);
                if (whole && SharedPlace(body, value, store, into, at))
                    continue;
                // ...and what it has of other places' (Lowerer.Collections.Held.cs)
                foreach (var link in HeldFrom(value))
                    if (!(whole && link.Place == place) && SharedLink(body, value, store, into, at, link.Deep(least)))
                        break;
            }
        }

        // A place stored as it is: true where that was refused.
        bool SharedPlace(SyntaxNode body, ExpressionSyntax value, SyntaxNode store, ExpressionSyntax into, (ISymbol Of, int Level) at)
        {
            var place = Strip(value);
            var type = model.GetTypeInfo(place).Type;
            // (What a list of the game's own objects holds has no copy that means the same: PCS0534 says so)
            if (AnyData() && HoldsChanged(type))
                return false;
            bool list = IsShared(type);
            var from = KeptAt(place);
            // `var all = hand; last = all;`: the place's own list, by a name
            bool named = list && place is IdentifierNameSyntax by && model.GetSymbolInfo(by).Symbol is ILocalSymbol of && !Reassigned(of) && NamesPlace(of) is ExpressionSyntax kept
                && of.DeclaringSyntaxReferences[0].GetSyntax() is SyntaxNode made && !GivenAnother(kept, DataEvents(body.FirstAncestorOrSelf<MemberDeclarationSyntax>())).Any(e => NamesOf(of, made).Any(use => MayComeBefore(e.Node, made, use)));
            // (`var all = hand; last = all; hand = new List<int>();`)
            if (named && HandedOver(value))
                return false;
            if (named)
                from = KeptAt(NamesPlace((ILocalSymbol)model.GetSymbolInfo(place).Symbol));
            var root = model.GetSymbolInfo(ChainThrough(place).Last()).Symbol;
            if (from.Of == null)
                return false;
            // (`if (!rows.TryGetValue(key, out var row)) { row = new List<int>(); rows[key] = row; }`: Lowerer.Collections.Slots.cs)
            if (root is ILocalSymbol slot && slot.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SingleVariableDesignationSyntax && ChangedThrough(slot))
                return false;
            // A struct copied into a local: what the local changes is CopyChanged's to say
            if (store is VariableDeclaratorSyntax copy)
                return CopyMisses(body, copy, place, from, root);
            bool own = root is ILocalSymbol || root is IParameterSymbol { RefKind: RefKind.None };
            // Two places of the match's are refused as they are written: SharesCollection
            if (list && !named && store is AssignmentExpressionSyntax { Parent: not InitializerExpressionSyntax } && (!own || Strip(value) is not IdentifierNameSyntax { } name || model.GetSymbolInfo(name).Symbol is IParameterSymbol))
                return false;
            // (`var laps = Result.Laps; laps[id] = 1; Result = new Result { Laps = laps };`: the list goes back where it was)
            if (at.Level == 0 && ChainThrough(place).Any(part => !(part is ElementAccessExpressionSyntax) && Same(model.GetSymbolInfo(part).Symbol, at.Of)) && store.Ancestors().OfType<AssignmentExpressionSyntax>().LastOrDefault() is AssignmentExpressionSyntax again && Same(PlaceRoot(again.Left), root) && IsWholePlace(again.Left))
                return false;
            // (`rows[0].From = rows;`: the property's `set` changes an element of the very list it's handed, and in C# finds the change there)
            bool within = store is AssignmentExpressionSyntax set && model.GetSymbolInfo(set.Left).Symbol is IPropertySymbol && Written(set.Left).Any(on => ReachOf(on, true, from.Of, root) >= from.Level);
            var told = within ? store : own ? ToldApart(body, store, from, root, at) : ReachAnywhere(from.Of) >= from.Level || ReachAnywhere(at.Of) >= at.Level && at.Of != null ? store : null;
            // (`kept.Add(bags[i]); bags.RemoveAt(i);`)
            if (told == null || !own && !list && TakenOut(store, new HeldLink { Place = place, Of = from.Of, Root = root, Level = from.Level }, at.Of))
                return false;
            string kind = list ? CollectionKind(type) : "struct's lists";
            string goes = into != null ? $"`{into}`" : at.Of != null ? $"`{at.Of.Name}`" : "it";
            int line = told.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
            string after = within ? "the `set` changes it" : told == store ? "code changes it later" : $"line {line} (`{Short(told)}`) changes it";
            if (list)
                RefuseAt(value, "PCS0402", $"{goes} and `{place}` can't share one {kind} in simulated code, and {after}. Store a copy: `{CopyOf(type, place.ToString())}`");
            else
                RefuseAt(value, "PCS0401", $"{goes} would be a copy of `{place}` with its own {string.Join(" and ", ((INamedTypeSymbol)type).GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && Shares(f.Type)).Select(f => "`" + f.Name + "`"))}, "
                    + $"and {after}. In C# both would change. Copy the list yourself, or keep one `{type.Name}` and its index.");
            return true;
        }

        // `var kept = bag; bag.items.Add(1);`, with `kept.items` read after: C#'s is the same list, and the copy's isn't.
        bool CopyMisses(SyntaxNode body, VariableDeclaratorSyntax copy, ExpressionSyntax place, (ISymbol Of, int Level) from, ISymbol root)
        {
            var local = model.GetDeclaredSymbol(copy);
            var reads = body.Under<MemberAccessExpressionSyntax>().Where(m => m.Expression is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local) && Shares(model.GetTypeInfo(m).Type)).ToList();
            if (reads.Count == 0)
                return false;
            var changes = ChangedPlaces(body).Where(change => ReachOf(change.Place, change.Set, from.Of, root) >= from.Level).Select(change => change.Node);
            // (by a method it calls too, where it is a field)
            if (IsKeptOutside(from.Of) && ReachAnywhere(from.Of) >= from.Level)
                changes = changes.Concat(body.Under<InvocationExpressionSyntax>().Where(call => CollectionChangedIn(call, from.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default))));
            foreach (var change in changes)
                if (RunsAfter(change, copy, copy) && reads.FirstOrDefault(read => RunsAfter(read, change, copy)) is MemberAccessExpressionSyntax missed)
                {
                    RefuseAt(change, "PCS0401", $"`{local.Name}` is a copy of `{place}`, so its `{missed.Name}` misses this change, which C# would show there too. Read `{place}.{missed.Name}` after it, or assign `{local.Name}` after it.");
                    return true;
                }
            return false;
        }

        // The line after `store` that tells what was stored from the one it was: a change of the local's own list, or one of
        // the stored with the local read after it. Null for none.
        SyntaxNode ToldApart(SyntaxNode body, SyntaxNode store, (ISymbol Of, int Level) from, ISymbol root, (ISymbol Of, int Level) at)
        {
            var declared = (root as ILocalSymbol)?.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (GivenNext(store, from.Of, root))
                return null;
            var changes = ChangedPlaces(body).Where(change => !store.Span.Contains(change.Node.Span) || !change.Node.Span.Contains(store.Span)).ToList();
            foreach (var (node, place, set) in changes)
                if (node != store && RunsAfter(node, store, declared) && ReachOf(place, set, from.Of, root) >= from.Level)
                    return node;
            if (at.Of == null)
                return null;
            var reads = body.Under<IdentifierNameSyntax>().Where(id => Same(model.GetSymbolInfo(id).Symbol, root) && !store.Span.Contains(id.Span)).ToList();
            foreach (var (node, place, set) in changes)
                if (node != store && RunsAfter(node, store, null) && ReachOf(place, set, at.Of) >= at.Level && reads.Any(read => RunsAfter(read, node, declared)))
                    return node;
            return null;
        }

        // Whether `node` may run after `first`: after it in the text, or in a loop with it that what they are of outlives.
        static bool RunsAfter(SyntaxNode node, SyntaxNode first, SyntaxNode declared) =>
            node.SpanStart >= first.Span.End && !Apart(node, first)
            || node.Ancestors().Any(loop => IsLoop(loop) && loop.Span.Contains(first.Span) && (declared == null || !loop.Span.Contains(declared.Span)));

        // In two branches of one `if` or `switch`, of which one runs
        static bool Apart(SyntaxNode a, SyntaxNode b)
        {
            foreach (var branch in b.Ancestors())
            {
                if (branch.Span.Contains(a.Span))
                    return false;
                if (branch.Parent is IfStatementSyntax test && test.Statement == branch && test.Else?.Span.Contains(a.Span) == true)
                    return true;
                if (branch is SwitchSectionSyntax && branch.Parent.Span.Contains(a.Span))
                    return true;
                // (what returns runs none of what is after it)
                if (branch is BlockSyntax block && block.Statements.LastOrDefault() is ReturnStatementSyntax or ThrowStatementSyntax && !block.Span.Contains(a.Span))
                    return true;
            }
            return false;
        }

        // Whether `use`, a later line, runs after `node` for no one value of the local that `declared` makes: it is in another
        // branch, or `node` is in one that ends the turn the local is of (`if (it.count == 0) { items.Remove(it); continue; }`).
        static bool NeverAfter(SyntaxNode use, SyntaxNode node, SyntaxNode declared)
        {
            if (node.Ancestors().Any(loop => IsLoop(loop) && loop.Span.Contains(use.Span) && !loop.Span.Contains(declared.Span)))
                return false;
            return Apart(use, node) || node.Ancestors().OfType<BlockSyntax>().TakeWhile(b => !b.Span.Contains(use.Span)).Any(b => b.Statements.LastOrDefault() is ContinueStatementSyntax or BreakStatementSyntax
                && b.Ancestors().FirstOrDefault(of => IsLoop(of) || of is SwitchStatementSyntax && b.Statements.Last() is BreakStatementSyntax) is SyntaxNode left && IsLoop(left) && left.Span.Contains(declared.Span));
        }

        // `rows.Add(row); row = new List<int>();`: the local, or the field, is another list before anything else reads it,
        // itself, by `name`, another one it is stored by, or in a method that is called.
        bool GivenNext(SyntaxNode store, ISymbol local, ISymbol name)
        {
            bool reads(IdentifierNameSyntax id) => model.GetSymbolInfo(id).Symbol is ISymbol read && (Same(read, local) || Same(read, name) || IsKeptOutside(local) && read is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } });
            if (!(store.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax line) || !(line.Parent is BlockSyntax block))
                return false;
            foreach (var next in block.Statements.Skip(block.Statements.IndexOf(line) + 1))
            {
                if (next is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax set } && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is IdentifierNameSyntax id
                    && Same(model.GetSymbolInfo(id).Symbol, local))
                    return !set.Right.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(reads);
                if (next.Under<IdentifierNameSyntax>().Any(reads))
                    return false;
            }
            return false;
        }

        // ---- A struct handed to a method ----

        // `static void Polish(Bag bag) { bag.gems[0] = 9; }`: C# hands over a copy of the struct with the caller's own list in
        // it, and the simulation one with a list of its own, so the change is lost (PCS0401). Not where the method gives the
        // struct a list of its own first, nor where it hands the struct back: then the call says whether it is lost.
        void HandedStructs(SyntaxNode body)
        {
            foreach (var parameter in (model.GetDeclaredSymbol(body) as IMethodSymbol)?.Parameters.AsEnumerable() ?? Enumerable.Empty<IParameterSymbol>())
                if (CopiedParameter(parameter, body) && !IsWaiting((IMethodSymbol)parameter.ContainingSymbol) && HandedChange(parameter) is ExpressionSyntax list && !HandsBackWhole(parameter))
                    RefuseAt(Writing(list), "PCS0401", $"`{parameter.Name}` is a copy, so this change to `{list}` is lost. {TakeByRef(parameter, list)}");
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.DeclaringSyntaxReferences.Length == 0 || method.ReturnsVoid || IsWaiting(method))
                    continue;
                foreach (var parameter in (method.ReducedFrom ?? method).OriginalDefinition.Parameters)
                    if (parameter.Type.TypeKind == TypeKind.Struct && HandedChange(parameter) is ExpressionSyntax list && HandsBackWhole(parameter) && HandedTo(call, method, parameter) is ExpressionSyntax handed && IsPlace(handed) && !GoesBack(body, call, handed))
                        RefuseAt(handed, "PCS0401", $"`{method.Name}` gets a copy of `{handed}`, so its change to `{list}` is lost here. Store what it returns: `{handed} = {Short(call)};`, or {TakeByRef(parameter, list, false)}");
            }
        }

        static string TakeByRef(IParameterSymbol parameter, ExpressionSyntax list, bool starts = true) =>
            $"{(starts ? "Take" : "take")} it as `ref {parameter.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {parameter.Name}` to change the caller's.";

        readonly Dictionary<ISymbol, ExpressionSyntax> handedChanges = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // The first list a method is handed, or one in a struct it is handed, that the method changes, as the method names it:
        // null for none.
        ExpressionSyntax HandedChange(IParameterSymbol parameter)
        {
            parameter = parameter.OriginalDefinition;
            if (parameter.RefKind != RefKind.None || !Shares(parameter.Type))
                return null;
            if (handedChanges.TryGetValue(parameter, out var known))
                return known;
            handedChanges[parameter] = null;
            if (!(parameter.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax))
                return null;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                return handedChanges[parameter] = ChangedPlaces(syntax).Where(change => ReachOf(change.Place, change.Set, parameter) >= 0 && !GivenItsOwn(syntax, change.Place, parameter)).Select(change => change.Place).FirstOrDefault();
            }
            finally
            {
                model = saved;
            }
        }

        // `bag.gems = new List<int>(bag.gems); bag.gems.Add(5);`: the list, or the struct, was made anew before the change.
        bool GivenItsOwn(SyntaxNode syntax, ExpressionSyntax changed, IParameterSymbol parameter)
        {
            var parts = ChainThrough(changed).ToList();
            var line = changed.FirstAncestorOrSelf<StatementSyntax>();
            return syntax.Under<AssignmentExpressionSyntax>().Any(set => set.IsKind(SyntaxKind.SimpleAssignmentExpression) && set.SpanStart < changed.SpanStart && !IsPlace(set.Right)
                && set.Parent is ExpressionStatementSyntax { Parent: BlockSyntax block } && block.Span.Contains(line.Span)
                && Same(model.GetSymbolInfo(Root(set.Left)).Symbol, parameter) && parts.Any(part => SamePlace(part, set.Left)));
        }

        // Whether a method hands back the struct it is handed (`return bag;`)
        bool HandsBackWhole(IParameterSymbol parameter)
        {
            parameter = parameter.OriginalDefinition;
            if (!(parameter.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is BaseMethodDeclarationSyntax syntax))
                return false;
            var of = ModelOf(syntax);
            return syntax.Under<ReturnStatementSyntax>().Any(given => given.Expression != null && Either(given.Expression).Any(e => Same(of.GetSymbolInfo(e).Symbol, parameter)));
        }

        // `bag = With(bag, gem);`, by any number of such calls (`bag = With(With(bag, 1), 2);`), or a local nothing reads after
        bool GoesBack(SyntaxNode body, InvocationExpressionSyntax call, ExpressionSyntax handed)
        {
            ExpressionSyntax whole = call;
            while (whole.Parent is ParenthesizedExpressionSyntax || whole.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax } } || whole.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax })
                whole = whole.Parent as ExpressionSyntax ?? (ExpressionSyntax)whole.Parent.Parent.Parent;
            if (whole.Parent is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && set.Right == whole && SamePlace(set.Left, handed))
                return true;
            if (!(model.GetSymbolInfo(ChainThrough(handed).Last()).Symbol is ILocalSymbol local))
                return false;
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            return !body.Under<IdentifierNameSyntax>().Any(id => !call.Span.Contains(id.Span) && Same(model.GetSymbolInfo(id).Symbol, local) && RunsAfter(id, call, declared));
        }

        // ---- A change of a copy ----

        // What a method of the game's hands back that is kept somewhere: the field, or the parameter. Null for a value of
        // its own.
        ExpressionSyntax HandsBack(ExpressionSyntax e) => HandedBack(e, new HashSet<ISymbol>(SymbolEqualityComparer.Default)).FirstOrDefault();

        // ...each it may, by any of its returns.
        List<ExpressionSyntax> HandedBack(ExpressionSyntax e, HashSet<ISymbol> seen)
        {
            var none = new List<ExpressionSyntax>();
            if (!(Strip(e) is InvocationExpressionSyntax call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return none;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (!seen.Add(method) || IsGenerated(method) || !(method.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax syntax))
                return none;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                var given = syntax.ExpressionBody != null ? new[] { syntax.ExpressionBody.Expression } : syntax.Under<ReturnStatementSyntax>().Select(r => r.Expression).Where(r => r != null);
                return given.SelectMany(Either).SelectMany(r => IsPlace(r) ? model.GetSymbolInfo(ChainThrough(r).Last()).Symbol is ILocalSymbol ? none : new List<ExpressionSyntax> { r } : HandedBack(r, seen)).ToList();
            }
            finally
            {
                model = saved;
            }
        }

        // What an expression may give: both sides of a `? :` or a `??`.
        static IEnumerable<ExpressionSyntax> Either(ExpressionSyntax e)
        {
            e = Strip(e);
            return e is ConditionalExpressionSyntax picked ? Either(picked.WhenTrue).Concat(Either(picked.WhenFalse))
                : e is BinaryExpressionSyntax either && either.IsKind(SyntaxKind.CoalesceExpression) ? Either(either.Left).Concat(Either(either.Right)) : new[] { e };
        }

        // The list, map or array that `place` is an element of where no place holds it: a call's, one made there, one of two
        ExpressionSyntax MadeWith(ExpressionSyntax place, bool element)
        {
            for (var e = Strip(place); ;)
                switch (e)
                {
                    // (of an object, whose field it is)
                    case MemberAccessExpressionSyntax m when model.GetTypeInfo(m.Expression).Type?.IsValueType == true:
                        e = Strip(m.Expression);
                        break;
                    case ElementAccessExpressionSyntax el when IsShared(model.GetTypeInfo(el.Expression).Type):
                        element = true;
                        e = Strip(el.Expression);
                        break;
                    default:
                        return element && (e is InvocationExpressionSyntax || IsMadeThere(e)) ? e : null;
                }
        }

        static bool IsMadeThere(ExpressionSyntax e) =>
            e is ConditionalExpressionSyntax or SwitchExpressionSyntax or BinaryExpressionSyntax or BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax;

        void CopyChangedAt(ExpressionSyntax at, ExpressionSyntax made) =>
            RefuseAt(at, "PCS0403", $"`{Short(made)}` gives a copy, so this change is lost. " + (HandsBack(made) is ExpressionSyntax whole ? $"Change `{whole}` itself."
                : made is ConditionalExpressionSyntax or SwitchExpressionSyntax or BinaryExpressionSyntax ? $"Change each {CollectionKind(model.GetTypeInfo(made).Type)} in an `if` of its own."
                : $"Store it first, and use that: `var {FormLocal(at, "copy")} = {Short(made)};`"));

        // Changes of what is a copy in C# or here, so that nothing is changed.
        void ChangedCopies(SyntaxNode body)
        {
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (!(call.Expression is MemberAccessExpressionSyntax on) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !Changes(method, on.Expression))
                    continue;
                // (`Rows().Reverse();` has its own words: Lowerer.Collections.Methods.cs)
                if (IsShared(method.ContainingType) && !RunsInPlace(method))
                    continue;
                // `(open ? rows : others).Add(1);`
                if (IsShared(method.ContainingType) && MadeWith(on.Expression, element: true) is ExpressionSyntax there && IsMadeThere(there))
                {
                    CopyChangedAt(call, there);
                    continue;
                }
                // `Rows()[0].Add(1);`
                if (Strip(on.Expression) is ElementAccessExpressionSyntax && Chain(on.Expression).Last() is InvocationExpressionSyntax gives && Chain(on.Expression).All(part => part == gives || part is ElementAccessExpressionSyntax)
                    && model.GetSymbolInfo(gives).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } })
                {
                    RefuseAt(call, "PCS0403", $"`{gives}` gives a copy, so this change is lost. " + (HandsBack(gives) is ExpressionSyntax whole ? $"Change `{whole}` itself." : $"Store it first, and use that: `var rows = {gives};`"));
                    continue;
                }
                foreach (var part in Chain(on.Expression))
                {
                    var type = model.GetTypeInfo(part).Type;
                    if (Strip(part) is InvocationExpressionSyntax made && model.GetSymbolInfo(made).Symbol is IMethodSymbol by && by.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(by)
                        && (IsShared(type) || type is { TypeKind: TypeKind.Struct }))
                    {
                        string name = FormLocal(call, "copy");
                        string rest = on.Expression.ToString().Substring(Math.Min(on.Expression.ToString().Length, part.ToString().Length));
                        RefuseAt(call, "PCS0403", $"`{made}` gives a copy, so this change is lost. "
                            + (HandsBack(made) is ExpressionSyntax kept && IsShared(type) ? $"Change `{kept}` itself." : $"Store it first, and use that: `var {name} = {made}; {name}{rest}.{on.Name}{call.ArgumentList};`"));
                        break;
                    }
                    // A struct out of a list or a dictionary is a copy in C# too; an array's element is the element
                    if (part is ElementAccessExpressionSyntax element && type is { TypeKind: TypeKind.Struct } && !IsArray(element.Expression) && IsShared(model.GetTypeInfo(element.Expression).Type))
                    {
                        string name = FormLocal(call, char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1));
                        string rest = on.Expression.ToString().Substring(Math.Min(on.Expression.ToString().Length, part.ToString().Length));
                        RefuseAt(call, "PCS0401", $"`{part}` is a copy, so this change is lost. Change a local and put it back: `var {name} = {part}; {name}{rest}.{on.Name}{call.ArgumentList}; {part} = {name};`");
                        break;
                    }
                    if (part is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol each && each.Type.TypeKind == TypeKind.Struct
                        && each.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop && code?.Found.ContainsKey(each) != true)
                    {
                        RefuseAt(call, "PCS0401", $"`{each.Name}` is a copy of the element, so this changes nothing in `{Short(loop.Expression)}`. Loop by index and put it back: `var {each.Name} = {Short(loop.Expression)}[i]; {call}; {Short(loop.Expression)}[i] = {each.Name};`");
                        break;
                    }
                    if (IsShared(type) || type == null || type.IsReferenceType)
                        break;
                }
            }
            // `Rows()[0] = 1;`, `(open ? rows : others)[i]++;`
            foreach (var place in Writes(body))
                if (MadeWith(place, element: false) is ExpressionSyntax made)
                    CopyChangedAt(place, made);
            // `var row = Row(); row.Add(1);` of a list the method keeps
            foreach (var v in body.Under<VariableDeclaratorSyntax>())
            {
                if (v.Initializer == null || !(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !Shares(local.Type) || !(HandsBack(v.Initializer.Value) is ExpressionSyntax kept) || AnyData() && HoldsChanged(local.Type))
                    continue;
                // (One it is handed back as it was given is the caller's own: SharedLink)
                if (ModelOf(kept).GetSymbolInfo(kept).Symbol is IParameterSymbol)
                    continue;
                var changed = ChangedPlaces(body).FirstOrDefault(change => change.Node.SpanStart > v.Span.End && ReachOf(change.Place, change.Set, local) >= 0);
                if (changed.Node != null)
                {
                    RefuseAt(changed.Node, "PCS0403", $"`{local.Name}` is a copy of `{kept}`, which `{Short(v.Initializer.Value)}` gives, so this change is lost. Change `{kept}` itself.");
                    continue;
                }
                var saved = model;
                foreach (var one in HandedBack(v.Initializer.Value, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))
                {
                    model = ModelOf(one);
                    var at = KeptAt(one);
                    model = saved;
                    if (at.Of is IFieldSymbol or IPropertySymbol && ChangedIn(body, v, at, NamesOf(local, v)) is SyntaxNode after)
                    {
                        RefuseAt(v.Initializer.Value, "PCS0403", $"`{local.Name}` is a copy of `{one}`, so it misses the change `{Short(after)}` makes. Assign `{local.Name}` after that change.");
                        break;
                    }
                }
            }
        }
    }
}
