// A dictionary's value, an object of the game's own class or a list, named by a loop or by TryGetValue and changed, read
// as the place it is kept at:
//
//     foreach (var pair in stocks) pair.Value.count++;
//     if (stocks.TryGetValue(id, out var stock)) stock.count++;
//
// In C# each name is the object the dictionary holds. The simulation keeps it at its key, so they are read as
//
//     foreach (var pairKey in stocks.Keys) stocks[pairKey].count++;
//     if (stocks.ContainsKey(id)) stocks[id].count++;
//
// with the usual "made the first time its key is met" beside it. What can't be is refused (PCS0536, MapRefused).

using System.Collections.Generic;
using System.Linq;
using System.Text;
using System;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages ValuesAsPlaces(Reading reading) =>
            DataPass(reading, n => n is CommonForEachStatementSyntax || n is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "TryGetValue" } } },
                (planner, member, change) => planner.MappedValues(member, change), data: false);

        // What names a value: its dictionary and its key, as the code read says them
        sealed class Mapped
        {
            public string Map, Key;
            public bool Pair;           // An entry (`pair.Value`), not the value itself
        }

        readonly Dictionary<ISymbol, Mapped> mapped = new Dictionary<ISymbol, Mapped>(SymbolEqualityComparer.Default);

        void MappedValues(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            foreach (var node in member.DescendantNodes())
            {
                var changes = new List<Rewrite>();
                if (node is ForEachStatementSyntax rows)
                    RowLoop(rows, changes);
                if (node is ForEachStatementSyntax parts && changes.Count == 0)
                    PartLoop(parts, changes);
                if (changes.Count > 0 || node is CommonForEachStatementSyntax loop && MapLoop(loop, changes) == null || node is InvocationExpressionSyntax call && MapTried(call, changes) == null)
                    foreach (var r in changes)
                        change(r);
            }
        }

        // Why a loop or a call can't be read so; an empty text where it is no such loop, or needs nothing.
        const string NotMapped = "";

        // The use a line before it moved the place of, where that is why
        SyntaxNode mapMoved;

        // What the dictionary an expression is keeps, where that is of a class the code changes.
        INamedTypeSymbol MapOf(ExpressionSyntax e) => MapValue(e) is INamedTypeSymbol value && IsChanged(value) ? value.OriginalDefinition : null;

        // What a dictionary keeps; null for any other expression.
        ITypeSymbol MapValue(ExpressionSyntax e) => IsCollection(model.GetTypeInfo(e).Type, "Dictionary") ? ((INamedTypeSymbol)model.GetTypeInfo(e).Type).TypeArguments[1] : null;

        // Whether an event may change what a dictionary keeps, for the code that names it `each`: the object, a list there
        // through its name, or an object in one.
        // (A list of values changed there by the dictionary's own name: ListsChanged)
        bool MayChangeValue(DataEvent e, ITypeSymbol value, ILocalSymbol each) =>
            value is INamedTypeSymbol data && IsDataClass(data) ? MayChange(e, data.OriginalDefinition)
                : e.Through.Contains(each, SymbolEqualityComparer.Default) || DataIn(value).Any(inner => IsChanged(inner) && e.Of.Any(changed => WithinData(inner, changed)));

        bool IsNamedMap(ExpressionSyntax map) => IsPlace(map) && Calm(map) && IsPlainIndex(map);

        // A place's text, with the names in it that are read as another place's.
        string Said(SyntaxNode e)
        {
            var by = new StringBuilder();
            int at = e.SpanStart;
            string text = e.SyntaxTree.GetText().ToString(e.Span);
            foreach (var (span, said) in e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Select(id => SaidAs(id)).Where(s => s.Text != null).OrderBy(s => s.Span.Start))
            {
                by.Append(text, at - e.SpanStart, span.Start - at).Append(said);
                at = span.End;
            }
            return by.Append(text, at - e.SpanStart, e.Span.End - at).ToString();
        }

        (TextSpan Span, string Text) SaidAs(IdentifierNameSyntax id)
        {
            if (mapped.Count == 0 || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol local) || !mapped.TryGetValue(local, out var of))
                return default;
            if (!of.Pair)
                return (id.Span, of.Map + "[" + of.Key + "]");
            return id.Parent is MemberAccessExpressionSyntax read && read.Expression == id ? (read.Span, read.Name.Identifier.ValueText == "Key" ? of.Key : of.Map + "[" + of.Key + "]") : default;
        }

        // ---- `foreach (var pair in stocks)`, `foreach (var stock in stocks.Values)`, `foreach (var (name, stock) in stocks)` ----

        string MapLoop(CommonForEachStatementSyntax loop, List<Rewrite> changes)
        {
            var over = Strip(loop.Expression);
            bool values = over is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } && model.GetSymbolInfo(over).Symbol is IPropertySymbol view && IsCollection(view.ContainingType, "Dictionary");
            var map = values ? Strip(((MemberAccessExpressionSyntax)over).Expression) : over;
            var value = MapValue(map);
            bool list = IsShared(value), holds = !list && IsHolder(value);
            if (value == null || !list && !holds && MapOf(map) == null)
                return NotMapped;
            var member = loop.Ancestors().OfType<MemberDeclarationSyntax>().First();
            ILocalSymbol each = null, key = null;
            if (loop is ForEachStatementSyntax one)
            {
                each = model.GetDeclaredSymbol(one) as ILocalSymbol;
            }
            else if (loop is ForEachVariableStatementSyntax { Variable: DeclarationExpressionSyntax { Designation: ParenthesizedVariableDesignationSyntax { Variables: { Count: 2 } parts } } } && !values)
            {
                if (!(parts[1] is SingleVariableDesignationSyntax second))
                    return NotMapped;
                each = model.GetDeclaredSymbol(second) as ILocalSymbol;
                key = parts[0] is SingleVariableDesignationSyntax first ? model.GetDeclaredSymbol(first) as ILocalSymbol : null;
            }
            if (holds && (each == null || !PartChanged(loop.Statement, each)))
                return NotMapped;
            // (An object taken apart from its key, `var (name, stock)`, is no name for a copy where it is only read either)
            if (each == null || (loop is ForEachStatementSyntax || list) && !holds && !DataEvents(loop.Statement).Any(e => MayChangeValue(e, value, each)) && !(list && (ListsChanged(loop, map) || PartChanged(loop.Statement, each))) || GivenOther(loop, map) != null) // (LoopOverOld's)
                return NotMapped;
            if (!IsNamedMap(map))
                return $"Store `{Brief(map)}` in a field first, and loop over that.";
            var uses = NamesOf(each, loop);
            if (Unsteady("the entry", $"can move the values of `{map}` while this loop changes them. Loop over a copy of the keys: `foreach (var key in new List<...>({map}.Keys))`.", uses, loop.Expression, map, DataEvents(member)) is (SyntaxNode moved, string text))
            {
                mapMoved = moved;
                return text;
            }
            bool pair = !values && key == null && loop is ForEachStatementSyntax;
            if (pair && uses.Any(id => !(id.Parent is MemberAccessExpressionSyntax read && read.Expression == id && read.Name.Identifier.ValueText is "Key" or "Value")))
                return $"Use only `{each.Name}.Key` and `{each.Name}.Value` in the loop.";
            string source = Said(map), number = key?.Name ?? FoundName(loop, each.Name + "Key");
            if (loop is ForEachStatementSyntax named)
            {
                changes.Add(new Rewrite(named.Type.Span, "var"));
                changes.Add(new Rewrite(named.Identifier.Span).Write(number, named.Identifier.Span));
            }
            else
            {
                var variable = ((ForEachVariableStatementSyntax)loop).Variable;
                changes.Add(new Rewrite(variable.Span).Write("var ").Write(number, variable.Span));
            }
            if (values)
                changes.Add(new Rewrite(((MemberAccessExpressionSyntax)over).Name.Span, "Keys"));
            else
                changes.Add(new Rewrite(new TextSpan(loop.Expression.Span.End, 0), ".Keys"));
            // (A local of a list is a list of its own: the place is said wherever it is named)
            if (pair || list || holds)
            {
                mapped[each] = new Mapped { Map = source, Key = number, Pair = pair };
                foreach (var id in uses)
                    changes.Add(new Rewrite(SaidAs(id).Span).Write(SaidAs(id).Text, SaidAs(id).Span));
                return null;
            }
            NameEach(loop, "var " + each.Name + " = " + source + "[" + number + "];", changes);
            return null;
        }

        // Whether a loop's body may change a collection in the one it goes through, by that one's own name.
        bool ListsChanged(CommonForEachStatementSyntax loop, ExpressionSyntax source) =>
            IsPlace(source) && KeptAt(source) is ({ } of, _) && CollectionChangedIn(loop.Statement, of, new HashSet<ISymbol>(SymbolEqualityComparer.Default));

        // ---- `foreach (var row in rows) row.Add(1);` ----

        // (...or changes one of a list in one, in a loop of its own)
        bool RowChanged(ForEachStatementSyntax loop, ExpressionSyntax source, ILocalSymbol each) =>
            ListsChanged(loop, source) || CollectionChangedIn(loop.Statement, each, new HashSet<ISymbol>(SymbolEqualityComparer.Default)) || ChangedPlaces(loop.Statement).Any(change => ReachOf(change.Place, change.Set, each) >= 0)
                || loop.Statement.DescendantNodesAndSelf().OfType<ForEachStatementSyntax>().Any(inner => IsPlace(Strip(inner.Expression)) && Same(model.GetSymbolInfo(Chain(inner.Expression).Last()).Symbol, each)
                    && IsShared(model.GetTypeInfo(inner.Expression).Type) && model.GetDeclaredSymbol(inner) is ILocalSymbol within && IsShared(within.Type) && RowChanged(inner, Strip(inner.Expression), within));

        // A loop over a list of lists whose body changes one: by number, each named as the place it is at.
        void RowLoop(ForEachStatementSyntax loop, List<Rewrite> changes)
        {
            var source = Strip(loop.Expression);
            var type = model.GetTypeInfo(source).Type;
            if (!(IsCollection(type, "List") || type is IArrayTypeSymbol { Rank: 1 }) || !IsShared(ElementOf(type)) || !IsNamedMap(source) || !(model.GetDeclaredSymbol(loop) is ILocalSymbol each)
                || !RowChanged(loop, source, each) || GivenOther(loop, source) != null) // (LoopOverOld's)
                return;
            string number = FoundName(loop, "i"), list = Said(source); // (What an error says of `rows[i]` can be written so)
            NumberLoop(loop, type, number, changes);
            NameEach(loop, "var " + each.Name + " = " + list + "[" + number + "];", changes);
        }

        // A loop's head by number, over the list as it is written there (a loop around this one may name its element in it).
        static void NumberLoop(ForEachStatementSyntax loop, ITypeSymbol type, string number, List<Rewrite> changes)
        {
            changes.Add(new Rewrite(TextSpan.FromBounds(loop.SpanStart, loop.Expression.SpanStart), "for (int " + number + " = 0; " + number + " < "));
            changes.Add(new Rewrite(TextSpan.FromBounds(loop.Expression.Span.End, loop.CloseParenToken.Span.End), (type is IArrayTypeSymbol ? ".Length; " : ".Count; ") + number + "++)"));
        }

        // ---- `foreach (var bag in bags) bag.gems.Add(7);` ----

        // A struct of the game's that has a list, an array, a dictionary: a copy of one has the same ones, in C#.
        static bool IsHolder(ITypeSymbol type) => !IsShared(type) && Shares(type);

        // Whether a loop's body changes what a struct it goes through has: by its name, by a local's of it, or by a loop's.
        bool PartChanged(SyntaxNode body, ILocalSymbol each) =>
            ChangedPlaces(body).Any(change => ReachOf(change.Place, change.Set, each) >= 0)
                || body.DescendantNodesAndSelf().OfType<ForEachStatementSyntax>().Any(inner => IsPlace(Strip(inner.Expression)) && Same(model.GetSymbolInfo(ChainThrough(Strip(inner.Expression)).Last()).Symbol, each)
                    && model.GetDeclaredSymbol(inner) is ILocalSymbol within && (IsShared(within.Type) ? RowChanged(inner, Strip(inner.Expression), within) : IsHolder(within.Type) && PartChanged(inner.Statement, within)));

        // A loop over structs whose body changes a list one has: C#'s `bag` is a copy that has the very `gems` of the one
        // in `bags`. By number, `bag` read as the place it is at, whose other fields are the copy's while the loop runs:
        // a List can't be given an element then, and an array whose elements it sets is left to be said (PartsRefused).
        void PartLoop(ForEachStatementSyntax loop, List<Rewrite> changes)
        {
            var source = Strip(loop.Expression);
            var type = model.GetTypeInfo(source).Type;
            if (!(IsCollection(type, "List") || type is IArrayTypeSymbol { Rank: 1 }) || !(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsHolder(each.Type) || !IsNamedMap(source)
                || !PartChanged(loop.Statement, each) || GivenOther(loop, source) != null
                || type is IArrayTypeSymbol && ChangedPlaces(loop.Statement).Any(change => Chain(change.Place).Any(part => part is ElementAccessExpressionSyntax && Same(model.GetTypeInfo(part).Type, each.Type))))
                return;
            var uses = NamesOf(each, loop);
            // (`bag.Take()`, the struct's own method that changes it, changes the copy)
            if (uses.Any(id => id.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax call } on && on.Expression == id && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, id)))
                return;
            // (`Fill(bag.gems)`: a method is handed no list in another, to change)
            if (ChangedPlaces(loop.Statement).Any(change => IsHanded(change.Place) && ReachOf(change.Place, change.Set, each) >= 0))
                return;
            string number = FoundName(loop, "i"), list = Said(source);
            NumberLoop(loop, type, number, changes);
            mapped[each] = new Mapped { Map = list, Key = number };
            foreach (var id in uses)
                changes.Add(new Rewrite(id.Span).Write(SaidAs(id).Text, id.Span));
        }

        // ...and one that can't be read so, with the loop to write
        void PartsRefused(SyntaxNode body)
        {
            foreach (var loop in body.Under<ForEachStatementSyntax>())
            {
                if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsHolder(each.Type) || !PartChanged(loop.Statement, each) || GivenOther(loop, LoopStart(loop)) != null) // (LoopOverOld says)
                    continue;
                var found = ChangedPlaces(loop.Statement).FirstOrDefault(change => ReachOf(change.Place, change.Set, each) >= 0);
                var start = LoopStart(loop);
                var type = model.GetTypeInfo(start).Type;
                bool listed = IsPlace(start) && (IsCollection(type, "List") || type is IArrayTypeSymbol { Rank: 1 });
                string from = listed ? start.ToString() : "list";
                string head = $"`{each.Name}` is a copy here, so this change is lost. Loop by index{(listed ? "" : " over the list it is kept in")}: `for (int i = 0; i < {from}.{(type is IArrayTypeSymbol ? "Length" : "Count")}; i++)`";
                RefuseAt(found.Node ?? loop.Expression, "PCS0403", found.Place != null && IsHanded(found.Place)
                    ? $"{head}. Start it with `var {each.Name} = {from}[i];` and end it with `{from}[i] = {each.Name};`."
                    : $"{head}, and use `{from}[i]` instead of `{each.Name}`.{(Strip(loop.Expression) == start ? "" : " Test each inside the loop.")}");
            }
        }

        // A loop's body begun with the line that names its element.
        static void NameEach(CommonForEachStatementSyntax loop, string named, List<Rewrite> changes)
        {
            var says = loop is ForEachStatementSyntax one ? one.Identifier.Span : ((ForEachVariableStatementSyntax)loop).Variable.Span;
            if (loop.Statement is BlockSyntax block)
            {
                changes.Add(new Rewrite(new TextSpan(block.OpenBraceToken.Span.End, 0)).Write(" ").Write(named, says));
                return;
            }
            changes.Add(new Rewrite(new TextSpan(loop.Statement.SpanStart, 0)).Write("{ ").Write(named, says).Write(" "));
            changes.Add(new Rewrite(new TextSpan(loop.Statement.Span.End, 0), " }"));
        }

        // ---- `stocks.TryGetValue(id, out var stock)` ----

        string MapTried(InvocationExpressionSyntax call, List<Rewrite> changes)
        {
            if (!(call.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "TryGetValue" } } } on) || call.ArgumentList.Arguments.Count != 2
                || !(call.ArgumentList.Arguments[1].Expression is DeclarationExpressionSyntax { Designation: SingleVariableDesignationSyntax named }) || MapOf(on.Expression) == null && !(IsShared(MapValue(on.Expression)) && HoldsChanged(MapValue(on.Expression))) || !(model.GetDeclaredSymbol(named) is ILocalSymbol local))
                return NotMapped;
            var map = Strip(on.Expression);
            var key = call.ArgumentList.Arguments[0].Expression;
            if (!IsNamedMap(map))
                return $"Store `{Brief(map)}` in a field first.";
            if (!IsPlainIndex(key) || !Calm(key))
                return $"Store the key in a local first: `var key = {Brief(key)};`";
            var member = call.Ancestors().OfType<MemberDeclarationSyntax>().First();
            var uses = NamesOf(local, named);
            string source = Said(map), at = Said(key), place = source + "[" + at + "]", name = local.Name;
            // Made here and stored at the key: a local of its own until it is
            var stores = new List<SyntaxNode>();
            foreach (var id in uses.ToList())
            {
                if (!(id.Parent is AssignmentExpressionSyntax set && set.Left == id))
                    continue;
                if (!set.IsKind(SyntaxKind.SimpleAssignmentExpression) || !IsMade(set.Right))
                    return $"Give `{name}` only a new object here, and store it: `{map}[{key}] = {name};`";
                // `stocks[id] = stock = new Stock();`
                if (set.Parent is AssignmentExpressionSyntax outer && outer.Right == set && outer.Parent is ExpressionStatementSyntax && IsAt(outer.Left, map, key))
                {
                    changes.Add(new Rewrite(TextSpan.FromBounds(set.SpanStart, set.Right.SpanStart), ""));
                    stores.Add(outer);
                    uses.Remove(id);
                    continue;
                }
                if (!(set.Parent is ExpressionStatementSyntax line) || !(line.Parent is BlockSyntax block))
                    return $"Store the new `{local.Type.Name}` when you make it: `{map}[{key}] = {name} = new {local.Type.Name}();`";
                var stored = block.Statements.Where(s => s.SpanStart > line.SpanStart).OfType<ExpressionStatementSyntax>().Select(s => (Line: s, By: StoredAt(s, local, map, key))).FirstOrDefault(s => s.By != null);
                if (stored.By == null)
                    return $"Store the new `{local.Type.Name}` in the same block: `{map}[{key}] = {name};`";
                string made = FoundName(call, name + "Made");
                changes.Add(new Rewrite(set.Left.Span).Write(local.Type.ToMinimalDisplayString(model, line.SpanStart) + " ").Write(made, set.Left.Span));
                stores.Add(stored.Line.Expression);
                uses.Remove(id);
                foreach (var between in uses.Where(u => u.SpanStart > line.SpanStart && u.Span.End <= stored.Line.Span.End).ToList())
                {
                    changes.Add(new Rewrite(between.Span).Write(made, between.Span));
                    uses.Remove(between);
                }
            }
            foreach (var id in uses)
            {
                SyntaxNode asked = id;
                while (asked.Parent is ParenthesizedExpressionSyntax)
                    asked = asked.Parent;
                if (asked.Parent is BinaryExpressionSyntax b && (IsNull(b.Left) || IsNull(b.Right) || b.IsKind(SyntaxKind.CoalesceExpression)) || asked.Parent is IsPatternExpressionSyntax || asked.Parent is ConditionalAccessExpressionSyntax)
                    return $"Test what `TryGetValue` returns instead of `{name}`: `if ({map}.TryGetValue({key}, out var {name}))`.";
                if (asked.Parent is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None))
                    return $"Hand `{name}` on without `{handed.RefKindKeyword}`.";
            }
            if (Unsteady("the value", $"can change what `{name}` refers to. Finish using `{name}` before that line, or call `TryGetValue` again after it.", uses, call, map, DataEvents(member).Where(e => !stores.Contains(e.Node)).ToList(), key) is (SyntaxNode moved, string text))
            {
                mapMoved = moved;
                return text;
            }
            mapped[local] = new Mapped { Map = source, Key = at };
            // (Asked for nothing but the value, which its place gives)
            if (call.Parent is ExpressionStatementSyntax alone)
            {
                changes.Add(new Rewrite(alone.Span, ";"));
            }
            else
            {
                changes.Add(new Rewrite(on.Name.Span).Write("ContainsKey", on.Name.Span));
                changes.Add(new Rewrite(TextSpan.FromBounds(call.ArgumentList.Arguments[0].Span.End, call.ArgumentList.CloseParenToken.SpanStart), ""));
            }
            foreach (var id in uses)
                changes.Add(new Rewrite(id.Span).Write(place, id.Span));
            return null;
        }

        bool IsAt(ExpressionSyntax e, ExpressionSyntax map, ExpressionSyntax key) =>
            Strip(e) is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1 && SamePlace(Strip(element.Expression), map) && SyntaxFactory.AreEquivalent(Strip(element.ArgumentList.Arguments[0].Expression), Strip(key));

        // `stocks[id] = stock;` or `stocks.Add(id, stock);`: what it stores, null for any other line.
        ExpressionSyntax StoredAt(ExpressionStatementSyntax s, ILocalSymbol local, ExpressionSyntax map, ExpressionSyntax key)
        {
            ExpressionSyntax value = null;
            if (s.Expression is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && IsAt(set.Left, map, key))
                value = set.Right;
            else if (s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" or "TryAdd" } } } on } call && call.ArgumentList.Arguments.Count == 2
                && SamePlace(Strip(on.Expression), map) && SyntaxFactory.AreEquivalent(Strip(call.ArgumentList.Arguments[0].Expression), Strip(key)))
                value = call.ArgumentList.Arguments[1].Expression;
            return value != null && Strip(value) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local) ? value : null;
        }

        // ---- What can't be read so ----

        // Said of the loop or the call, once: what the lines after it say of its names is the same. True where it is.
        bool MapRefused(SyntaxNode node)
        {
            var none = new List<Rewrite>();
            mapMoved = null;
            string why = node is CommonForEachStatementSyntax loop ? MapLoop(loop, none) : node is InvocationExpressionSyntax call ? MapTried(call, none) : NotMapped;
            if (string.IsNullOrEmpty(why) || node is ForEachStatementSyntax each && !DataEvents(each.Statement).Any(e => e.Of.Count > 0 && model.GetDeclaredSymbol(each) is ILocalSymbol local && e.Through.Contains(local, SymbolEqualityComparer.Default)))
                return false;
            RefuseAt(mapMoved ?? (node is CommonForEachStatementSyntax over ? over.Expression : node), "PCS0536", why);
            return true;
        }
    }
}
