// An object of the game's data handed from one place to another:
//
//     var taken = items[0]; items.RemoveAt(0); spare.Add(taken);
//     spare.AddRange(items); items.Clear();
//     var t = items[i]; items[i] = items[j]; items[j] = t;
//     items = items.Where(i => i.count > 0).ToList();
//     last = hand; hand = new List<int>();
//
// In C# there is one object all along, and here a value is copied. The two come to the same where the place it is
// copied from is given up before anything can tell, on the next line or further on (Lowerer.Data.GivenUp.cs): then what
// is stored is no second place for it (PCS0534), and a local taken so is a value of the code's own, as one made with
// `new` is. One that is changed in between is read as taken out later (Lowerer.ReadAs.Taken.cs).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        readonly Dictionary<ISymbol, bool> dataTakenOut = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // The statement after the one a node is in, in the same block.
        static StatementSyntax NextLine(SyntaxNode node)
        {
            var line = node.FirstAncestorOrSelf<StatementSyntax>();
            var lines = line?.Parent is BlockSyntax block ? block.Statements : line?.Parent is SwitchSectionSyntax section ? section.Statements : default;
            int at = lines.Count == 0 ? -1 : lines.IndexOf(line);
            return at >= 0 && at + 1 < lines.Count ? lines[at + 1] : null;
        }

        // Whether a statement takes away what a place holds, so that no more is there: the element removed or another put
        // over it, the list it is in emptied or given another, those a `Where` finds removed by the same test. `by`: the
        // local that names it.
        bool Vacates(StatementSyntax s, ExpressionSyntax place, ILocalSymbol by = null)
        {
            place = Strip(place);
            if (!(s is ExpressionStatementSyntax line) || !OnlyOne(place))
                return false;
            // `var item = bag[0]; chest.Add(item); bag[0] = new Item();`
            var held = place;
            if (place is IdentifierNameSyntax one && RemovedByTest(model.GetSymbolInfo(one).Symbol as ILocalSymbol, line)) // (Lowerer.ReadAs.Taken.cs)
                return true;
            if (place is IdentifierNameSyntax name && model.GetSymbolInfo(name).Symbol is ILocalSymbol local)
                held = FoundList(local, model) == null && !Reassigned(local) && BoundTo(local) is ExpressionSyntax bound && IsPlace(bound) && !(model.GetSymbolInfo(bound).Symbol is ILocalSymbol) ? bound : null;
            // `foreach (var item in bag) { if (item.count < 3) low.Add(item); else keep.Add(item); } bag = keep;` (ToldBefore says of which)
            if (KeptFrom(line, out _, out bool unknown) is ExpressionSyntax rested && (SamePlace(rested, FirstOf(place)) || held != null && InListOf(rested, held)) && !NamedElsewhere(rested, line, by))
                return true;
            if (unknown)
                return false;
            // `var dead = foes.Where(f => f.hp <= 0).ToList(); foes.RemoveAll(f => f.hp <= 0);`, or `foes = foes.Where(f => f.hp > 0).ToList();`
            if (FirstOf(place) is ExpressionSyntax all && all != place && IsPlace(all) && !(line.Expression is AssignmentExpressionSyntax { Right: InvocationExpressionSyntax }) && !(line.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "RemoveAll" } } } }))
                return Vacates(s, all, by);
            if (place is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } from } where)
                return LambdaOf(where) is LambdaExpressionSyntax { ExpressionBody: { } picked } first && Calm(picked) && (line.Expression is AssignmentExpressionSyntax rest
                    ? rest.IsKind(SyntaxKind.SimpleAssignmentExpression) && SamePlace(rest.Left, from.Expression) && (CopiedList(Strip(rest.Right)) ?? Strip(rest.Right)) is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } again } kept
                        && SamePlace(again.Expression, from.Expression) && LambdaOf(kept) is LambdaExpressionSyntax { ExpressionBody: { } left } second && SameTest(picked, first, left, second, true)
                    : line.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "RemoveAll" } } } taking } removes && SamePlace(taking.Expression, from.Expression)
                        && LambdaOf(removes) is LambdaExpressionSyntax { ExpressionBody: { } gone } third && SameTest(picked, first, gone, third, false));
            if (line.Expression is AssignmentExpressionSyntax set)
            {
                if (!set.IsKind(SyntaxKind.SimpleAssignmentExpression) || held == null || !IsPlace(held) || !Calm(held) || !IsPlainIndex(held) || ChangedFirst(set, held))
                    return false;
                return SamePlace(set.Left, held) ? held == place || IsMade(set.Right) : IsMade(set.Right) && InListOf(set.Left, held) && !NamedElsewhere(set.Left, line, by);
            }
            if (!(line.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || method.ContainingType?.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic")
                return false;
            var arguments = call.ArgumentList.Arguments;
            switch (method.Name)
            {
                case "Clear":
                    return SamePlace(on.Expression, place) || held != null && Calm(held) && IsPlainIndex(held) && InListOf(on.Expression, held);
                case "Remove" when arguments.Count == 1 && place is IdentifierNameSyntax && IsCollection(method.ContainingType, "List"):
                    return SamePlace(arguments[0].Expression, place);
                case "RemoveAt" or "Remove" when arguments.Count == 1:
                {
                    if (place is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol named && !Reassigned(named) && BoundTo(named) is ElementAccessExpressionSyntax bound)
                        place = bound;
                    return (method.Name == "RemoveAt" || IsCollection(method.ContainingType, "Dictionary")) && place is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1
                        && Calm(element) && IsPlainIndex(element.ArgumentList.Arguments[0].Expression) && SamePlace(on.Expression, element.Expression) && SamePlace(arguments[0].Expression, element.ArgumentList.Arguments[0].Expression);
                }
            }
            return false;
        }

        // Whether what is at a place is there alone, and not in a list that this one was made of: `var all = bag.ToList(); all.RemoveAt(0);`.
        bool OnlyOne(ExpressionSyntax place)
        {
            if (!HoldsChanged(model.GetTypeInfo(place).Type) || !(RootOf(FirstOf(place)) is ILocalSymbol list) || !IsShared(list.Type) || IsTakenOut(list))
                return true;
            return BoundTo(list) is ExpressionSyntax made && (IsMade(made) && !CopiesList(made) || MakesNew(made)) && (!(list.DeclaringSyntaxReferences[0].GetSyntax() is VariableDeclaratorSyntax v) || PickOf(list, v) == null);
        }

        // Whether `place` is an element of `list`, or in one: `bag` of `bag[0]`.
        bool InListOf(ExpressionSyntax list, ExpressionSyntax place) =>
            !(model.GetSymbolInfo(Strip(list)).Symbol is ILocalSymbol or IParameterSymbol) && Chain(place).OfType<ElementAccessExpressionSyntax>().Any(at => SamePlace(at.Expression, list));

        // Whether a local but `by` may still have the list that `line` puts another in place of: `var old = bag;`.
        bool NamedElsewhere(ExpressionSyntax list, StatementSyntax line, ILocalSymbol by)
        {
            var field = model.GetSymbolInfo(Strip(list)).Symbol;
            bool names(ExpressionSyntax of) => ChainThrough(of).Any(part => Same(model.GetSymbolInfo(part).Symbol, field));
            if (field == null || line.Ancestors().OfType<ForEachStatementSyntax>().Any(loop => names(loop.Expression)))
                return true;
            return line.Ancestors().OfType<MemberDeclarationSyntax>().First().Under<IdentifierNameSyntax>().Any(use => model.GetSymbolInfo(use).Symbol is ILocalSymbol local && !Same(local, by)
                && local.DeclaringSyntaxReferences[0].GetSyntax() is SyntaxNode declared && declared.SpanStart < line.SpanStart
                && (use.SpanStart > line.Span.End || line.Ancestors().Any(loop => IsLoop(loop) && !loop.Span.Contains(declared.Span)))
                && names(FoundList(local, model) ?? use));
        }

        // Whether what a place is given is worked out by code that changes what is there first: `held = Next();`, whose
        // `Next` does `held.count++`.
        bool ChangedFirst(AssignmentExpressionSyntax set, ExpressionSyntax place)
        {
            if (!set.Right.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax || n is AwaitExpressionSyntax || n is SimpleNameSyntax))
                return false;
            StudyData();
            var data = DataIn(model.GetTypeInfo(place).Type).ToList();
            var names = new HashSet<ISymbol>(ChainThrough(place).Select(part => model.GetSymbolInfo(part).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);
            return DataEvents(set.Parent).Any(e => e.Node != set && (data.Any(type => MayChange(e, type)) || KnownOf(e) is not DataEvent known || known.Whole.Concat(known.Grown).Any(names.Contains)));
        }

        // A local that is given what a place holds as the place is given up: from then on the only one that has it.
        bool IsTakenOut(ILocalSymbol local)
        {
            if (dataTakenOut.TryGetValue(local, out bool known))
                return known;
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            bool taken = dataTakenOut[local] = false; // (asked again as what else names its list is looked for)
            // The dead of a list, which is left with the others: its own list, of objects nothing else has
            if (PickedOf(local.Type) != null && declared is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax { Value: ExpressionSyntax list }, Parent: VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax made } })
                taken = (CopiedList(Strip(list)) ?? (Strip(list) is InvocationExpressionSyntax ? Strip(list) : null)) is ExpressionSyntax picked && GivenUp(list, picked, local) != null;
            if (IsDataClass(local.Type))
            {
                if (declared is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax { Value: ExpressionSyntax value }, Parent: VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax line } })
                    taken = IsPlace(Strip(value)) && GivenUp(value, value, local) != null;
                // `line.TryDequeue(out var q)`, `byId.Remove(id, out var gone)`
                else if (declared is SingleVariableDesignationSyntax)
                    taken = declared.Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault() is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method
                        && method.Name is "TryDequeue" or "TryPop" or "Remove" && method.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic";
            }
            return dataTakenOut[local] = taken;
        }

        // The list `items.ToList()` or `new List<Item>(items)` copies.
        ExpressionSyntax CopiedList(ExpressionSyntax value) => value switch
        {
            InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToList" or "ToArray" } } } on } call when call.ArgumentList.Arguments.Count == 0 => Strip(on.Expression),
            BaseObjectCreationExpressionSyntax { Initializer: null, ArgumentList: { Arguments: { Count: 1 } } } made when IsCollection(model.GetTypeInfo(made).Type, "List") => Strip(made.ArgumentList.Arguments[0].Expression),
            _ => null,
        };

        // Whether storing what a place holds makes the line after mean another place: put in front of it in its own list,
        // or what its number reads changed (`held = deck[held.id]; deck.RemoveAt(held.id);`); or a line before did,
        // where a local names it.
        bool Shifts(ExpressionStatementSyntax line, ExpressionSyntax place)
        {
            var list = (place as ElementAccessExpressionSyntax)?.Expression;
            if (place is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol named)
            {
                var from = named.DeclaringSyntaxReferences[0].GetSyntax();
                if (BoundTo(named) is ElementAccessExpressionSyntax bound && !Reassigned(named) && FoundList(named, model) == null)
                {
                    if (Unsteady("it", "", new List<IdentifierNameSyntax> { id }, from, bound, DataEvents(line.Ancestors().OfType<MemberDeclarationSyntax>().First())) != null)
                        return true;
                    place = bound;
                    list = bound.Expression;
                }
                else
                    list = FoundList(named, model) ?? (from is ForEachStatementSyntax around ? LoopedPlace(around, model) : null);
            }
            bool reads(ExpressionSyntax changed) => place.Under<ElementAccessExpressionSyntax>().Concat(place is ElementAccessExpressionSyntax at ? new[] { at } : new ElementAccessExpressionSyntax[0])
                .SelectMany(e => e.ArgumentList.Under<ExpressionSyntax>()).Any(e => SamePlace(e, changed));
            if (line.Expression is AssignmentExpressionSyntax set)
                return reads(set.Left);
            return line.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } && (reads(on.Expression) || on.Name.Identifier.ValueText is "Insert" or "InsertRange" && list != null && SamePlace(on.Expression, list));
        }

        // `foreach (var foe in dead) graves.Add(foe);`, where `dead` is a list of this code's own that nothing names again.
        bool EmptiedAfter(ExpressionSyntax value, ExpressionStatementSyntax line)
        {
            if (!(Strip(value) is IdentifierNameSyntax id) || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol each) || !(each.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop)
                || line.Ancestors().First(IsLoop) != loop || !(OwnedLocal(loop.Expression) is ILocalSymbol list) || loop.Ancestors().Any(around => IsLoop(around) && !around.Span.Contains(list.DeclaringSyntaxReferences[0].Span)))
                return false;
            var (put, type) = (PutOf(value), ((INamedTypeSymbol)each.Type).OriginalDefinition);
            return !loop.Statement.Under<IdentifierNameSyntax>().Any(use => use != id && use.SpanStart > line.SpanStart && Same(model.GetSymbolInfo(use).Symbol, each) && !RunsApart(line, use))
                && !loop.Ancestors().OfType<MemberDeclarationSyntax>().First().Under<IdentifierNameSyntax>().Any(use => use.SpanStart > loop.Expression.Span.End && model.GetSymbolInfo(use).Symbol is ILocalSymbol named && !Same(named, each)
                    && (Same(OwnedLocal(use), list) || IsPartOf(named, list)))
                // (One changed by another name is one that an earlier turn may have stored)
                && !DataEvents(loop.Statement).Any(e => MayChange(e, type) && !line.Span.Contains(e.Node.Span) && !(!e.Reaches && PickTarget(e.Node) is ExpressionSyntax target && NamesIt(target, put)));
        }

        // Whether a line that stores what a place holds does nothing else to it: a method that is handed it may change it
        // through its parameter, which is the place, and nothing by another way.
        bool StoresOnly(ExpressionSyntax value)
        {
            if (!(value.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: ExpressionSyntax call } } argument) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.DeclaringSyntaxReferences.Length == 0)
                return true;
            if (!(RunsOf(method) is DataEvent runs) || !(model.GetTypeInfo(value).Type is INamedTypeSymbol type))
                return false;
            var place = Strip(value) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local
                ? FoundList(local, model) ?? (local.DeclaringSyntaxReferences[0].GetSyntax() is ForEachStatementSyntax loop ? LoopedPlace(loop, model) : BoundTo(local)) : Strip(value);
            if (place == null || Chain(place).Any(e => model.GetSymbolInfo(e).Symbol is ISymbol named && runs.Whole.Contains(named, SymbolEqualityComparer.Default)))
                return false;
            var changed = runs.Of.Count(of => WithinData(type.OriginalDefinition, of));
            return changed == 0 || changed == HandedChanges(ParameterOf(argument), new HashSet<ISymbol>(SymbolEqualityComparer.Default));
        }

        // How many changes a method, and those it hands a parameter on to, make through it.
        int HandedChanges(IParameterSymbol parameter, HashSet<ISymbol> seen)
        {
            if (parameter == null || !seen.Add(parameter) || !(parameter.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode syntax))
                return 0;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                var type = ((INamedTypeSymbol)parameter.Type).OriginalDefinition;
                return DataEvents(syntax).Where(e => Same(e.Root?.OriginalDefinition, parameter)).Sum(e => e.Of.Count(of => WithinData(type, of)))
                    + syntax.Under<ArgumentSyntax>().Where(a => Strip(a.Expression) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol?.OriginalDefinition, parameter)).Sum(a => HandedChanges(ParameterOf(a), seen));
            }
            finally
            {
                model = saved;
            }
        }

        // Whether what is stored is handed over: the place it is in is given up after it, and a local that names it is not
        // named again.
        bool HandedOver(ExpressionSyntax value)
        {
            if (!(value.FirstAncestorOrSelf<StatementSyntax>() is ExpressionStatementSyntax line) || !StoresOnly(value))
                return false;
            if (EmptiedAfter(value, line))
                return true;
            // (`spare = items;` is the one list by two names, which a `Clear` empties for both: only a copy keeps them)
            bool copied = value.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "AddRange" or "InsertRange" } } } } } };
            var place = Strip(value);
            for (; CopiedList(place) is ExpressionSyntax of; copied = true)
                place = of;
            var local = Strip(value) is IdentifierNameSyntax id ? model.GetSymbolInfo(id).Symbol as ILocalSymbol : null;
            if (GivenUp(value, place, local) is not StatementSyntax next || Shifts(line, place))
                return false;
            // (`last = hand; hand.Add(9); hand = new List<int>();`: the 9 is in both)
            if (!copied && IsShared(model.GetTypeInfo(place).Type))
            {
                var (scope, uses) = (line.Ancestors().OfType<MemberDeclarationSyntax>().First(), next.Under<IdentifierNameSyntax>().Take(1).ToList());
                if (ChangedIn(scope, line, KeptAt(place), uses) != null || local != null && NamesPlace(local) is ExpressionSyntax named && ChangedIn(scope, line, KeptAt(named), uses) != null)
                    return false;
            }
            // (`spare = items; items = items.Where(...).ToList();`: those kept are in both)
            if (next is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax given } && model.GetTypeInfo(place).Type is ITypeSymbol list && IsShared(list) && (HoldsChanged(list) || Shares(Within(list, 1)))
                && model.GetSymbolInfo(place).Symbol is ISymbol of0 && given.Right.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(name => Same(model.GetSymbolInfo(name).Symbol, of0)))
                return false;
            if (!copied && next is ExpressionStatementSyntax { Expression: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Clear" } } } on } } && SamePlace(on.Expression, place))
                return false;
            return local == null || !line.Ancestors().OfType<MemberDeclarationSyntax>().First().Under<IdentifierNameSyntax>().Any(use => use.SpanStart > next.Span.End && use.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(use).Symbol, local));
        }

        // `new List<Item>(items)`: another list of the same objects, as `items.ToList()` is.
        bool CopiesList(ExpressionSyntax made) => made is BaseObjectCreationExpressionSyntax && CopiedList(made) is ExpressionSyntax of && PickedOf(model.GetTypeInfo(made).Type) != null && PickedOf(model.GetTypeInfo(of).Type) != null;

        // ...where it is only read as what `ToList()` gives is: a local's (one whose elements are changed is read as a list
        // of their places: Lowerer.ReadAs.Picked.cs), what a loop goes through, a chain's start, what a method is handed.
        bool ReadsCopy(BaseObjectCreationExpressionSyntax copy)
        {
            if (!CopiesList(copy))
                return false;
            SyntaxNode at = copy;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent switch
            {
                EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: VariableDeclarationSyntax { Parent: LocalDeclarationStatementSyntax _ } } } => true,
                ForEachStatementSyntax loop => loop.Expression == at,
                MemberAccessExpressionSyntax on => on.Expression == at,
                ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } => model.GetSymbolInfo(call).Symbol is IMethodSymbol method && method.DeclaringSyntaxReferences.Length > 0,
                ArgumentSyntax { Parent: { Parent: BaseObjectCreationExpressionSyntax again } } => ReadsCopy(again),
                AssignmentExpressionSyntax set => set.Right == at && OfItself(Strip(set.Left), copy),
                _ => false,
            };
        }

        // What a refused store is told where it could be a move.
        string MoveHint(ExpressionSyntax value)
        {
            var place = Strip(value);
            if (!(value.FirstAncestorOrSelf<StatementSyntax>() is ExpressionStatementSyntax { Parent: BlockSyntax }))
                return "";
            if (place is ElementAccessExpressionSyntax { ArgumentList: { Arguments: { Count: 1 } } } element && IsCollection(model.GetTypeInfo(element.Expression).Type, "List") && Calm(element) && IsPlainIndex(element.ArgumentList.Arguments[0].Expression))
                return $"To move it, take it out first (`var moved = {element}; {element.Expression}.RemoveAt({element.ArgumentList.Arguments[0]});`), then store `moved`. ";
            return value.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "AddRange" } } } } } } && IsPlace(place) && IsCollection(model.GetTypeInfo(place).Type, "List")
                ? $"To move them, add `{place}.Clear();` on the next line. " : "";
        }

        // `items = items.OrderBy(...).ToList();`, or by a local made so: a list of its own elements put in its place.
        bool OfItself(ExpressionSyntax list, ExpressionSyntax value)
        {
            value = Strip(value);
            if (!IsPlace(list) || !Calm(list) || !IsPlainIndex(list) || PickedOf(model.GetTypeInfo(list).Type) == null)
                return false;
            if (value is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && BoundTo(local) is ExpressionSyntax made && (made is InvocationExpressionSyntax || CopiesList(made)))
            {
                var scope = id.Ancestors().OfType<MemberDeclarationSyntax>().First();
                var line = id.FirstAncestorOrSelf<StatementSyntax>();
                var from = local.DeclaringSyntaxReferences[0].GetSyntax();
                // (The local is a copy: nothing may change one of them, or what the list holds, while there are two)
                var type = PickedOf(local.Type);
                if (type == null || NamesOf(local, from).Any(use => use.SpanStart > line.Span.End) || line.Ancestors().Any(loop => IsLoop(loop) && !loop.Span.Contains(from.Span))
                    || DataEvents(scope).Any(e => e.Node.SpanStart > from.Span.End && e.Node.SpanStart < line.SpanStart && MayChange(e, type)))
                    return false;
                value = made;
            }
            // (Their places, put back as the elements: Lowerer.ReadAs.Picked.cs)
            if (value is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Expression: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Select" } } } } select } }
                && LambdaOf(select) is LambdaExpressionSyntax { ExpressionBody: ElementAccessExpressionSyntax at } && SamePlace(at.Expression, list))
                return true;
            return (value is InvocationExpressionSyntax || value is BaseObjectCreationExpressionSyntax) && PickChain(new Pick { Source = Strip(list) }, value, out _);
        }

        // `(items[i], items[j]) = (items[j], items[i]);`: the same places on both sides, each once. Any other tuple's
        // parts are stored one by one.
        void DataTuple(TupleExpressionSyntax into, TupleExpressionSyntax from)
        {
            var left = into.Arguments.Select(a => Strip(a.Expression)).ToList();
            var right = from.Arguments.Select(a => Strip(a.Expression)).ToList();
            var rest = left.ToList();
            bool traded = left.All(e => IsPlace(e) && Calm(e) && IsPlainIndex(e)) && right.All(e =>
            {
                int at = rest.FindIndex(other => SamePlace(other, e));
                if (at >= 0)
                    rest.RemoveAt(at);
                return at >= 0;
            });
            if (traded)
                return;
            for (int i = 0; i < right.Count && i < left.Count; i++)
                DataStored(right[i], "`" + left[i] + "`");
        }
    }
}
