// An object of the game's data handed from one place to another:
//
//     var taken = items[0]; items.RemoveAt(0); spare.Add(taken);
//     spare.AddRange(items); items.Clear();
//     var t = items[i]; items[i] = items[j]; items[j] = t;
//     items = items.Where(i => i.count > 0).ToList();
//
// In C# there is one object all along, and here a value is copied. The two come to the same where the place it is
// copied from is given up on the very next line, so that nothing can tell: then what is stored is no second place
// for it (PCS0534), and a local taken so is a value of the code's own, as one made with `new` is. Lines further apart
// are read as these (Lowerer.ReadAs.Taken.cs).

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
        // over it, the list emptied or given another, those a `Where` finds removed by the same test.
        bool Vacates(StatementSyntax s, ExpressionSyntax place)
        {
            place = Strip(place);
            if (!(s is ExpressionStatementSyntax line))
                return false;
            if (line.Expression is AssignmentExpressionSyntax set)
                return set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !(place is IdentifierNameSyntax local && model.GetSymbolInfo(local).Symbol is ILocalSymbol) && IsPlace(place) && Calm(place) && IsPlainIndex(place) && SamePlace(set.Left, place);
            if (!(line.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || method.ContainingType?.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic")
                return false;
            var arguments = call.ArgumentList.Arguments;
            switch (method.Name)
            {
                case "Clear":
                    return SamePlace(on.Expression, place);
                case "Remove" when arguments.Count == 1 && place is IdentifierNameSyntax && IsCollection(method.ContainingType, "List"):
                    return SamePlace(arguments[0].Expression, place);
                case "RemoveAt" or "Remove" when arguments.Count == 1:
                {
                    if (place is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol named && !Reassigned(named) && BoundTo(named) is ElementAccessExpressionSyntax bound)
                        place = bound;
                    return (method.Name == "RemoveAt" || IsCollection(method.ContainingType, "Dictionary")) && place is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1
                        && Calm(element) && IsPlainIndex(element.ArgumentList.Arguments[0].Expression) && SamePlace(on.Expression, element.Expression) && SamePlace(arguments[0].Expression, element.ArgumentList.Arguments[0].Expression);
                }
                case "RemoveAll" when arguments.Count == 1:
                {
                    return place is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } from } where && where.ArgumentList.Arguments.Count == 1
                        && SamePlace(from.Expression, on.Expression) && SyntaxFactory.AreEquivalent(where.ArgumentList.Arguments[0].Expression, arguments[0].Expression);
                }
            }
            return false;
        }

        // A local that is given what a place holds as the place is given up: from then on the only one that has it.
        bool IsTakenOut(ILocalSymbol local)
        {
            if (dataTakenOut.TryGetValue(local, out bool known))
                return known;
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            bool taken = false;
            if (IsDataClass(local.Type))
            {
                if (declared is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax { Value: ExpressionSyntax value }, Parent: VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax line } })
                    taken = IsPlace(Strip(value)) && NextLine(line) is StatementSyntax next && Vacates(next, value);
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

        // `foreach (var item in loot) bag.Add(item); loot.Clear();`: each is stored once, and none is left.
        bool EmptiedAfter(ExpressionSyntax value, ExpressionStatementSyntax line)
        {
            if (!(Strip(value) is IdentifierNameSyntax id) || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol each) || !(each.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop)
                || line.Ancestors().First(IsLoop) != loop || !IsPlace(loop.Expression) || !Calm(loop.Expression) || !IsPlainIndex(loop.Expression) || !IsCollection(model.GetTypeInfo(loop.Expression).Type, "List")
                || !(NextLine(loop) is ExpressionStatementSyntax { Expression: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Clear" } } } } } next) || !Vacates(next, loop.Expression))
                return false;
            // (One left before the end leaves the rest where they are, and the loop's line is not the last then)
            return !loop.Statement.DescendantNodesAndSelf().Any(n => n is ReturnStatementSyntax || n is GotoStatementSyntax || n is AwaitExpressionSyntax || n is YieldStatementSyntax)
                && !loop.Statement.Under<IdentifierNameSyntax>().Any(use => use != id && use.SpanStart > line.SpanStart && Same(model.GetSymbolInfo(use).Symbol, each) && !RunsApart(line, use));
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

        // Whether what is stored is handed over: the place it is in is given up on the next line, and a local that names
        // it is not named again.
        bool HandedOver(ExpressionSyntax value)
        {
            if (!(value.FirstAncestorOrSelf<StatementSyntax>() is ExpressionStatementSyntax line) || !StoresOnly(value))
                return false;
            if (EmptiedAfter(value, line))
                return true;
            if (!(NextLine(line) is StatementSyntax next))
                return false;
            // (`spare = items;` is the one list by two names, which a `Clear` empties for both: only a copy keeps them)
            bool copied = value.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "AddRange" or "InsertRange" } } } } } };
            var place = Strip(value);
            for (; CopiedList(place) is ExpressionSyntax of; copied = true)
                place = of;
            if (!copied && next is ExpressionStatementSyntax { Expression: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Clear" } } } } } || !Vacates(next, place) || Shifts(line, place))
                return false;
            return !(Strip(value) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local)
                || !line.Ancestors().OfType<MemberDeclarationSyntax>().First().Under<IdentifierNameSyntax>().Any(use => use.SpanStart > next.Span.End && use.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(use).Symbol, local));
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
            if (value is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && BoundTo(local) is InvocationExpressionSyntax made)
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
            return value is InvocationExpressionSyntax && PickChain(new Pick { Source = Strip(list) }, value, out _);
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
