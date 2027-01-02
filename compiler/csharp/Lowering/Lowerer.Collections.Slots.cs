// A list a dictionary's TryGetValue hands out, which the code changes after. In C# the list is the dictionary's own,
// so the change goes into the dictionary; a Purr map holds values, and `out` hands out a copy. Where the place can
// be named, the list is the map's slot (`map[key]`) wherever it is read, as a local that is another place's list
// is (`var items = bag.items;`, Lowerer.Statements.cs): the get-or-add form
//
//     if (!byTeam.TryGetValue(team, out List<Unit> list)) { list = new List<Unit>(); byTeam[team] = list; }
//     list.Add(unit);
//
// is `if (!byTeam.Has(team)) { byTeam[team] = []; } byTeam[team].Add(unit);`. Where it can't, it is refused with
// what to write. A local of a value, or a list only given another list, is `out mut` (Lowerer.Expressions.cs).

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The statements a get-or-add form puts its new list in the map with (`byTeam[team] = list;`): the slot is
        // given the list where the local is, so the statement is none of the simulation's
        readonly HashSet<SyntaxNode> slotted = new HashSet<SyntaxNode>();

        // ...and those that give the local and the map the new list at once (`byTeam[team] = list = new List<Unit>();`):
        // the local, which is the slot, and the list
        readonly Dictionary<SyntaxNode, (ILocalSymbol Local, ExpressionSyntax Made)> slotGiven = new Dictionary<SyntaxNode, (ILocalSymbol, ExpressionSyntax)>();

        // `byTeam[team] = list = new List<Unit>();` or `list = byTeam[team] = new List<Unit>();`: the new list, or null.
        ExpressionSyntax BothGiven(StatementSyntax s, ExpressionSyntax map, ExpressionSyntax key, ILocalSymbol local)
        {
            if (!(s is ExpressionStatementSyntax line && line.Expression is AssignmentExpressionSyntax outer && outer.IsKind(SyntaxKind.SimpleAssignmentExpression)
                  && Strip(outer.Right) is AssignmentExpressionSyntax inner && inner.IsKind(SyntaxKind.SimpleAssignmentExpression)
                  && Strip(inner.Right) is BaseObjectCreationExpressionSyntax made))
                return null;
            bool named(ExpressionSyntax e) => Strip(e) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local);
            bool slot(ExpressionSyntax e) => Strip(e) is ElementAccessExpressionSyntax at && at.ArgumentList.Arguments.Count == 1
                && SamePlace(at.Expression, map) && SamePlace(at.ArgumentList.Arguments[0].Expression, key);
            return named(outer.Left) && slot(inner.Left) || slot(outer.Left) && named(inner.Left) ? made : null;
        }

        // `map.TryGetValue(key, out List<T> list)` where the code changes `list` after: `map.Has(key)`, with `list`
        // named `map[key]`; null where the local is not such a list.
        string MapSlot(InvocationExpressionSyntax call)
        {
            var args = call.ArgumentList.Arguments;
            if (args.Count != 2 || !args[1].RefKindKeyword.IsKind(SyntaxKind.OutKeyword) || !(args[1].Expression is DeclarationExpressionSyntax d)
                || !(d.Designation is SingleVariableDesignationSyntax single) || !(model.GetDeclaredSymbol(single) is ILocalSymbol local)
                || !IsShared(local.Type))
                return null;
            var map = call.Expression is MemberAccessExpressionSyntax access ? access.Expression : null;
            bool changed = ChangedThrough(local);
            // (...or where the dictionary's own is changed before `list` is read)
            var stale = changed || map == null || !IsPlace(map) ? null : ChangedIn(ScopeOf(local), call, Deeper(KeptAt(map)), NamesOf(local, single));
            if (!changed && stale == null)
                return null;
            var key = args[0].Expression;
            string name = single.Identifier.ValueText;
            StatementSyntax insert = null;
            ExpressionSyntax both = null;
            string why = map != null ? SlotRefused(call, map, key, local, out insert, out both) : null;
            if (SayCopies && (map == null || why != null || SlotMoves(call, map, insert, local))) // (The list itself, by its name: Lowerer.Sharing.cs)
                return null;
            if (stale != null && why != null)
                return RefuseAt(call, "PCS0403", $"`{name}` is a copy in simulated code, so it misses the change `{Short(stale)}` makes ({why}). Ask for it again after that change.");
            if (map == null || why != null)
            {
                string place = (map != null ? map.ToString() : "map") + "[" + key + "]";
                string made = "new " + local.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) + "()", kind = CollectionKind(local.Type);
                return RefuseAt(call, "PCS0400", $"`{name}` is a copy, so changes to it are lost{(why != null ? " (" + why + ")" : "")}. Use `{place}` directly: `if (!{(map != null ? map.ToString() : "map")}.ContainsKey({key})) {place} = {made};`");
            }
            if (both != null)
                slotGiven[insert] = (local, both);
            else if (insert != null)
                slotted.Add(insert);
            string m = Expression(map), k = Expression(key);
            borrows[local] = m + "[" + k + "]";
            return m + ".Has(" + k + ")";
        }

        // Why `list` can't be named `map[key]` where it is read, or null where it can; `insert` is the get-or-add
        // form's statement that puts the new list in the map.
        string SlotRefused(InvocationExpressionSyntax call, ExpressionSyntax map, ExpressionSyntax key, ILocalSymbol local, out StatementSyntax insert, out ExpressionSyntax made)
        {
            insert = null;
            made = null;
            string name = local.Name;
            if (!IsPlace(map) || !Calm(map) || !Calm(key))
                return $"`{(Calm(map) && IsPlace(map) ? key : map)}` is computed on this line";
            // The `if` it tests, and whether it tests that the key is missing
            SyntaxNode test = call;
            while (test.Parent is ParenthesizedExpressionSyntax)
                test = test.Parent;
            bool missing = false;
            if (test.Parent is PrefixUnaryExpressionSyntax not && not.IsKind(SyntaxKind.LogicalNotExpression))
            {
                missing = true;
                test = not;
                while (test.Parent is ParenthesizedExpressionSyntax)
                    test = test.Parent;
            }
            if (!(test.Parent is IfStatementSyntax tested) || tested.Condition != test)
                return "the call isn't an `if` condition";
            // Where `list` can be named: the block the `if` stands in, each time around it a `list` of its own
            var scope = tested.Parent is BlockSyntax around ? around : ScopeOf(local);
            // What `list` is given: in the get-or-add form, the new list, as the `if`'s first statement
            StatementSyntax first = null;
            if (missing)
            {
                first = tested.Statement is BlockSyntax block ? block.Statements.FirstOrDefault() : tested.Statement;
                // `byTeam[team] = list = new List<Unit>();`, either way round: both in one statement
                if (BothGiven(first, map, key, local) is ExpressionSyntax both)
                {
                    insert = first;
                    made = both;
                    first = null;
                }
                if (!(first is ExpressionStatementSyntax written && written.Expression is AssignmentExpressionSyntax given && given.IsKind(SyntaxKind.SimpleAssignmentExpression)
                      && Strip(given.Left) is IdentifierNameSyntax named && Same(model.GetSymbolInfo(named).Symbol, local)
                      && Strip(given.Right) is ObjectCreationExpressionSyntax or ImplicitObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax))
                    first = null;
            }
            foreach (var given in scope.Under<AssignmentExpressionSyntax>())
                if (Strip(given.Left) is IdentifierNameSyntax named && Same(model.GetSymbolInfo(named).Symbol, local) && given.Parent != first && (made == null || !insert.Span.Contains(given.Span)))
                    return $"line {LineOf(given)} assigns it another {CollectionKind(local.Type)}";
            if (first != null)
            {
                // ...and the map, the new list
                insert = (tested.Statement as BlockSyntax)?.Statements.Skip(1).FirstOrDefault(s => s is ExpressionStatementSyntax e && Inserts(e.Expression, map, key, local));
                if (insert == null)
                    return $"the new {CollectionKind(local.Type)} isn't stored with `{map}[{key}] = {name};` in the same block";
            }
            // Nothing after the call changes the map or what the key is worked out of
            var keyed = key.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Select(id => model.GetSymbolInfo(id).Symbol)
                .Where(s => s is ILocalSymbol || s is IParameterSymbol || s is IFieldSymbol || s is IPropertySymbol).ToList();
            foreach (var target in Writes(scope))
            {
                if (target.SpanStart < call.Span.End || insert != null && insert.Span.Contains(target.Span))
                    continue;
                var stripped = Strip(target);
                if (SamePlace(stripped, map) || stripped is ElementAccessExpressionSyntax element && SamePlace(element.Expression, map))
                    return $"line {LineOf(target)} changes the dictionary";
                var root = model.GetSymbolInfo(Root(target)).Symbol;
                if (keyed.Any(s => Same(s, root)))
                    return $"line {LineOf(target)} changes `{Root(target)}`, which the key uses";
            }
            foreach (var changing in scope.Under<InvocationExpressionSyntax>())
                if (changing.SpanStart > call.Span.End && (insert == null || !insert.Span.Contains(changing.Span)) && changing.Expression is MemberAccessExpressionSyntax on
                    && model.GetSymbolInfo(changing).Symbol is IMethodSymbol m && Changes(m, on.Expression) && SamePlace(on.Expression, map))
                    return $"line {LineOf(changing)} changes the dictionary";
            return null;
        }

        // `map[key] = list`, `map.Add(key, list)` or `map.TryAdd(key, list)`.
        bool Inserts(ExpressionSyntax e, ExpressionSyntax map, ExpressionSyntax key, ILocalSymbol local)
        {
            bool IsLocal(ExpressionSyntax given) => Strip(given) is IdentifierNameSyntax named && Same(model.GetSymbolInfo(named).Symbol, local);
            if (e is AssignmentExpressionSyntax a && a.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(a.Left) is ElementAccessExpressionSyntax slot
                && slot.ArgumentList.Arguments.Count == 1 && SamePlace(slot.Expression, map) && SamePlace(slot.ArgumentList.Arguments[0].Expression, key))
                return IsLocal(a.Right);
            return e is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax access && access.Name.Identifier.ValueText is "Add" or "TryAdd"
                && call.ArgumentList.Arguments.Count == 2 && SamePlace(access.Expression, map) && SamePlace(call.ArgumentList.Arguments[0].Expression, key)
                && IsLocal(call.ArgumentList.Arguments[1].Expression);
        }

        // Whether two expressions name one place: the same fields, locals and parameters, `this.` or not.
        bool SamePlace(ExpressionSyntax a, ExpressionSyntax b)
        {
            a = Unthis(Strip(a));
            b = Unthis(Strip(b));
            switch (a)
            {
                case IdentifierNameSyntax x when b is IdentifierNameSyntax y:
                    return model.GetSymbolInfo(x).Symbol is ISymbol named && Same(named, model.GetSymbolInfo(y).Symbol);
                case MemberAccessExpressionSyntax x when b is MemberAccessExpressionSyntax y:
                    return model.GetSymbolInfo(x).Symbol is ISymbol member && Same(member, model.GetSymbolInfo(y).Symbol) && SamePlace(x.Expression, y.Expression);
                case ElementAccessExpressionSyntax x when b is ElementAccessExpressionSyntax y:
                    return x.ArgumentList.Arguments.Count == y.ArgumentList.Arguments.Count && SamePlace(x.Expression, y.Expression)
                        && x.ArgumentList.Arguments.Zip(y.ArgumentList.Arguments, (p, q) => SamePlace(p.Expression, q.Expression)).All(same => same);
                default:
                    return SyntaxFactory.AreEquivalent(a, b);
            }
        }

        static ExpressionSyntax Unthis(ExpressionSyntax e) =>
            e is MemberAccessExpressionSyntax m && m.Expression is ThisExpressionSyntax ? m.Name : e;

        // Whether the code changes what a reference-typed local holds (`list.Add(x)`, `list[i] = x`, handed to what
        // changes it), not only gives the local another one.
        bool ChangedThrough(ILocalSymbol local)
        {
            var scope = ScopeOf(local);
            foreach (var target in Writes(scope))
            {
                if (!Same(model.GetSymbolInfo(Root(target)).Symbol, local) || ThroughIdentity(target) || ThroughAsset(target))
                    continue;
                if (Strip(target) is IdentifierNameSyntax && target.Parent is AssignmentExpressionSyntax given && given.Left == target)
                    continue;
                return true;
            }
            foreach (var call in scope.Under<InvocationExpressionSyntax>())
                if (CalledWithin(call) is ExpressionSyntax access && model.GetSymbolInfo(call).Symbol is IMethodSymbol m && Changes(m, access)
                    && Same(model.GetSymbolInfo(Root(access)).Symbol, local))
                    return true;
            return false;
        }

        // A local handed out by `out` that the code changes after is `out mut`: a value (C#'s own is a copy too), or a
        // reference it only gives another one. A list it changes is the map's slot (MapSlot), or stays read-only.
        bool OutMut(ILocalSymbol local)
        {
            if (!mutableLocals.Contains(local) && !(IsTakenOut(local) && ChangedThrough(local)))
                return false;
            if (local.Type.IsValueType)
            {
                if (!SayCopies)
                    OutCopyChanged(local);
                return true;
            }
            return SayCopies || !ChangedThrough(local) || IsTakenOut(local); // (one taken out is its own: Lowerer.Data.Moved.cs)
        }

        // A struct handed out by `out` (`world.TryGet<Hero>(entity, out var hero)`), then changed through a list it holds: in
        // C# that is the list of the place it came from, in the simulation the copy's. Fine where the copy is stored after
        // (`world.Set(entity, hero)`), and refused where it isn't: the change would be lost.
        void OutCopyChanged(ILocalSymbol local)
        {
            if (!local.Type.GetMembers().OfType<IFieldSymbol>().Any(f => !f.IsStatic && IsShared(f.Type)))
                return;
            var scope = ScopeOf(local);
            bool Ours(ExpressionSyntax e) => Same(model.GetSymbolInfo(Root(e)).Symbol, local);
            // The list in `hero.Taken[0]` or `hero.Taken`, as the code names it
            ExpressionSyntax ListOf(ExpressionSyntax e)
            {
                for (; e != null; e = e is MemberAccessExpressionSyntax m ? Strip(m.Expression) : e is ElementAccessExpressionSyntax at ? Strip(at.Expression) : null)
                    if (e is MemberAccessExpressionSyntax && IsShared(model.GetTypeInfo(e).Type))
                        return e;
                return null;
            }
            var changed = new List<(ExpressionSyntax At, ExpressionSyntax List)>();
            foreach (var target in Writes(scope).Where(t => Ours(t) && !ThroughIdentity(t) && !ThroughAsset(t)))
            {
                // (`hero.Taken = other` gives the copy another list: that one is its own)
                var place = Strip(target);
                if (ListOf(place) is ExpressionSyntax list && (list != place || target.Parent is ArgumentSyntax))
                    changed.Add((target, list));
            }
            foreach (var call in scope.Under<InvocationExpressionSyntax>())
                if (call.Expression is MemberAccessExpressionSyntax access && Ours(access.Expression) && model.GetSymbolInfo(call).Symbol is IMethodSymbol m
                    && Changes(m, access.Expression) && ListOf(Strip(access.Expression)) is ExpressionSyntax list)
                    changed.Add((call, list));
            foreach (var (at, list) in changed)
            {
                bool stored = scope.Under<IdentifierNameSyntax>().Any(name => name.SpanStart > at.Span.End && Same(model.GetSymbolInfo(name).Symbol, local)
                    && (name.Parent is ArgumentSyntax || name.Parent is ReturnStatementSyntax || name.Parent is AssignmentExpressionSyntax given && given.Right == name));
                if (!stored)
                    Report(at, "PCS0401", $"`{local.Name}` is a copy, so this changes only the copy's `{((MemberAccessExpressionSyntax)list).Name}`. {StoreBack(local)}");
            }
        }

        // How a struct handed out by `out` is put back where it came from
        string StoreBack(ILocalSymbol local)
        {
            var call = local.DeclaringSyntaxReferences[0].GetSyntax().Ancestors().OfType<InvocationExpressionSyntax>().FirstOrDefault();
            if (call?.Expression is MemberAccessExpressionSyntax on && call.ArgumentList.Arguments.Count == 2 && model.GetSymbolInfo(call).Symbol is IMethodSymbol m)
            {
                string from = call.ArgumentList.Arguments[0].ToString();
                if (m.Name == "TryGet" && IsPurr(m.ContainingType, "World"))
                    return $"Write it back after: `{on.Expression}.Set({from}, {local.Name});`";
                if (m.Name == "TryGetValue")
                    return $"Write it back after: `{on.Expression}[{from}] = {local.Name};`";
            }
            return $"Store `{local.Name}` where it belongs after the change.";
        }

        // A local that no line names after its declaration
        bool NeverNamed(ILocalSymbol local) =>
            !ScopeOf(local).Under<IdentifierNameSyntax>()
                .Any(name => name.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(name).Symbol, local));

        static SyntaxNode ScopeOf(ILocalSymbol local) =>
            local.DeclaringSyntaxReferences[0].GetSyntax().Ancestors().First(a => a is MemberDeclarationSyntax || a is LocalFunctionStatementSyntax || a is AnonymousFunctionExpressionSyntax);

        static int LineOf(SyntaxNode node) => node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
    }
}
