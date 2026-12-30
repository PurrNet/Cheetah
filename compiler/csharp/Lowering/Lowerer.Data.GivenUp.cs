// The line that gives up an object which a line before it put somewhere else:
//
//     low.Add(bag[0]); more.Add(bag[1]); gold--; bag.Clear();
//     foreach (var item in bag) { if (item.count < 3) low.Add(item); else keep.Add(item); } bag = keep;
//
// From the store to that line C# has the one object in two places, and the simulation a copy in each. They stay the same
// where no line in between changes one of them, and none puts that object in a third place, which would keep a copy more.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // An object named where the code puts it somewhere: `item`, `bag[i]`, `bag.Where(b => b.count < 3).ToList()`'s
        sealed class PutObject
        {
            public ExpressionSyntax Value;
            public ExpressionSyntax List;                       // The list it is an element of, or is in one of
            public StatementSyntax Turn;                        // The loop each turn of which has another: `foreach (var item in bag)`, `for (int i = 0; ...; i++)` of `bag[i]`
            public readonly HashSet<string> Names = new HashSet<string>();  // The locals that name it
            public readonly List<(ExpressionSyntax List, ExpressionSyntax At)> Elements = new List<(ExpressionSyntax, ExpressionSyntax)>();
            public readonly List<PutTest> Tests = new List<PutTest>();
        }

        // What was asked of an object before it was put, by an `if` or a `Where`; `Not` where the answer was no
        sealed class PutTest
        {
            public ExpressionSyntax Of;
            public bool Not;
            public HashSet<string> Names;
            public List<string> Elements = new List<string>();
        }

        // The later line that takes away what `place` holds, once `value`, which is that or a name for it, is put somewhere
        // else. Null for none, or where a line in between may tell the two apart. `by`: the local that has it from there on.
        StatementSyntax GivenUp(ExpressionSyntax value, ExpressionSyntax place, ILocalSymbol by = null) => WithNames(() => GivenUpNamed(value, place, by));

        StatementSyntax GivenUpNamed(ExpressionSyntax value, ExpressionSyntax place, ILocalSymbol by)
        {
            var from = value.FirstAncestorOrSelf<StatementSyntax>();
            if (from == null)
                return null;
            PutObject put = null;
            if (Vacating(from, place, by) is not StatementSyntax line)
            {
                put = PutOf(value);
                if (put.Turn == null || put.List == null || Leaves(put.Turn, null) || Vacating(put.Turn, put.List, by) is not StatementSyntax after)
                    return null;
                line = after;
                place = put.List;
            }
            else if (NextLine(from) == line && KeptFrom(line, out _) == null && !from.Under<ExpressionSyntax>().Any(e => e != value && !value.Span.Contains(e.Span) && !e.Span.Contains(value.Span) && (e is IdentifierNameSyntax || e is ElementAccessExpressionSyntax) && HoldsChanged(model.GetTypeInfo(e).Type)))
                return line; // (Nothing in between, and nothing else named)
            return ToldBefore(line, put ?? PutOf(value), place, by) ? null : line;
        }

        // The first line sure to run after `from`, past the end of the branches it is in, that vacates `place`.
        StatementSyntax Vacating(StatementSyntax from, ExpressionSyntax place, ILocalSymbol by)
        {
            for (var at = from; at != null;)
            {
                if (NextLine(at) is StatementSyntax next && at.Parent is BlockSyntax or SwitchSectionSyntax)
                {
                    if (Vacates(next, place, by))
                        return next;
                    if (Leaves(next, null))
                        return null;
                    at = next;
                    continue;
                }
                var up = at.Parent is BlockSyntax block ? block : (SyntaxNode)at;
                at = up != at && up.Parent is BlockSyntax ? (StatementSyntax)up : up.Parent is ElseClauseSyntax other ? other.Parent as IfStatementSyntax : up.Parent as IfStatementSyntax;
            }
            return null;
        }

        // Whether a statement may end before its end: by leaving the method, or a loop it is in. A wait lets other code run.
        static bool Leaves(StatementSyntax s, StatementSyntax loop) =>
            s.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).Any(n => n is ReturnStatementSyntax || n is GotoStatementSyntax || n is ThrowStatementSyntax || n is AwaitExpressionSyntax || n is YieldStatementSyntax
                || (n is BreakStatementSyntax || n is ContinueStatementSyntax) && !n.Ancestors().TakeWhile(a => a != s.Parent).Any(a => IsLoop(a) || n is BreakStatementSyntax && a is SwitchStatementSyntax));

        // Whether a line from the store to `line`, or from where the list that `line` puts there is made, may change the
        // object, move what it is in, or put it in another place too.
        bool ToldBefore(StatementSyntax line, PutObject put, ExpressionSyntax place, ILocalSymbol by)
        {
            var from = put.Value.FirstAncestorOrSelf<StatementSyntax>();
            var first = put.Value.Ancestors().OfType<StatementSyntax>().FirstOrDefault(s => s.Parent == line.Parent);
            if (first == null)
                return true;
            // (`for (int i = 0; i < 2; i++) low.Add(item);`: one object each time)
            if (LoopsOf(put.Value, line.Parent).Any(loop => loop != put.Turn))
                return true;
            var kept = KeptFrom(line, out var keeps);
            if (keeps != null)
            {
                if (keeps.DeclaringSyntaxReferences[0].GetSyntax().FirstAncestorOrSelf<StatementSyntax>() is not StatementSyntax made || made.Parent != line.Parent || made.SpanStart > line.SpanStart)
                    return true;
                first = made.SpanStart < first.SpanStart ? made : first;
            }
            var lines = LinesOf(line).Where(s => s.SpanStart >= first.SpanStart && s.SpanStart < line.SpanStart).ToList();
            var types = DataIn(model.GetTypeInfo(put.Value).Type).Where(IsChanged).ToList();
            var events = DataEvents(line.Ancestors().OfType<MemberDeclarationSyntax>().First()).Where(e => e.Node.SpanStart >= first.SpanStart && e.Node.SpanStart < line.SpanStart && !from.Span.Contains(e.Node.Span)).ToList();
            StudyData();
            foreach (var e in events)
            {
                if (!types.Any(type => MayChange(e, type)))
                    continue;
                // (Before it is put, and by its own name in a loop: the next turn's is another)
                bool own = put.Turn == null || !put.Turn.Span.Contains(e.Node.Span) || !e.Reaches && PickTarget(e.Node) is ExpressionSyntax target && NamesIt(target, put);
                if (!own || e.Node.SpanStart > from.SpanStart && !RunsOnlyOne(put.Value, e.Node, put.Turn) || LoopsOf(e.Node, line.Parent).Any(loop => loop != put.Turn && loop.Span.Contains(put.Value.Span)))
                    return true;
            }
            if (Unsteady("it", "", line.Under<IdentifierNameSyntax>().Take(1).ToList(), null, FirstOf(place), events) != null)
                return true;
            // (`dead = foes.Where(f => f.hp < low).ToList(); low = 2; foes.RemoveAll(f => f.hp < low);`: not the same ones)
            if (Strip(place) is InvocationExpressionSyntax where && LambdaOf(where) is LambdaExpressionSyntax picks && line.Under<LambdaExpressionSyntax>().Any())
            {
                var asked = new PutObject();
                Asks(asked, picks);
                if (asked.Tests.Any(test => !Holds(test, lines, events)))
                    return true;
            }
            foreach (var other in OthersIn(lines, put, place))
                if (MayBeOne(put, other, line.Parent, lines, events))
                    return true;
            return kept != null && (keeps == null || PutsIn(keeps, kept, lines) is not List<PutObject> those || those.Any(other => MayBeOne(put, other, line.Parent, lines, events)));
        }

        static SyntaxList<StatementSyntax> LinesOf(StatementSyntax line) => line.Parent is BlockSyntax block ? block.Statements : line.Parent is SwitchSectionSyntax section ? section.Statements : default;

        static IEnumerable<SyntaxNode> LoopsOf(SyntaxNode node, SyntaxNode within) => node.Ancestors().TakeWhile(a => a != within).Where(IsLoop);

        // Whether a place is reached by a name the object has where it is put.
        bool NamesIt(ExpressionSyntax place, PutObject put) =>
            Chain(place).Any(part => part is IdentifierNameSyntax id && put.Names.Contains(id.Identifier.ValueText) || part is ElementAccessExpressionSyntax at && at.ArgumentList.Arguments.Count == 1
                && put.Elements.Any(e => SamePlace(e.List, at.Expression) && SamePlace(e.At, at.ArgumentList.Arguments[0].Expression)));

        // `items = kept;`, or as it is read (Lowerer.ReadAs.Picked.cs): the list of what is left of `items`. Null for any other line.
        ExpressionSyntax KeptFrom(StatementSyntax line, out ILocalSymbol kept) => KeptFrom(line, out kept, out _);

        // `unknown`: where it is a list of some stored list's elements, and which can't be said.
        ExpressionSyntax KeptFrom(StatementSyntax line, out ILocalSymbol kept, out bool unknown)
        {
            (kept, unknown) = (null, false);
            if (!(line is ExpressionStatementSyntax { Expression: AssignmentExpressionSyntax set }) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression) || PickedOf(model.GetTypeInfo(set.Left).Type) == null)
                return null;
            var list = Strip(set.Left);
            var from = Strip(set.Right);
            if (from is IdentifierNameSyntax given && model.GetSymbolInfo(given).Symbol is ILocalSymbol other && other.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax w && PickOf(other, w) is { Refused: not null })
                unknown = true;
            if (from is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Expression: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Select" } } } of } select } }
                && LambdaOf(select) is LambdaExpressionSyntax { ExpressionBody: ElementAccessExpressionSyntax at } && SamePlace(at.Expression, list))
                from = Strip(of.Expression);
            else if (!(from is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol own && own.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax v && PickOf(own, v) is { Refused: null, Source: not null } pick && SamePlace(pick.Source, list)))
                return null;
            kept = from is IdentifierNameSyntax name ? model.GetSymbolInfo(name).Symbol as ILocalSymbol : null;
            return list;
        }

        // What a list of a stored list's elements, or of their numbers there, was given in `lines`. Null where that can't be said.
        List<PutObject> PutsIn(ILocalSymbol kept, ExpressionSyntax list, List<StatementSyntax> lines)
        {
            var puts = new List<PutObject>();
            if (!(kept.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: EqualsValueClauseSyntax { Value: ExpressionSyntax made } } v) || Reassigned(kept))
                return null;
            bool numbers = !(PickedOf(kept.Type) is INamedTypeSymbol);
            var start = Strip(made);
            if (!(start is BaseObjectCreationExpressionSyntax { Initializer: null } fresh && (fresh.ArgumentList?.Arguments.Count ?? 0) == 0))
            {
                var put = PutOf(start);
                if (Strip(FirstOf(start)) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol before && !Same(before, kept))
                {
                    if (PutsIn(before, list, lines) is not List<PutObject> those)
                        return null;
                    puts.AddRange(those);
                }
                else
                    puts.Add(put);
            }
            foreach (var use in NamesOf(kept, v))
                if (use.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax call } on && on.Name.Identifier.ValueText is "Add" or "Insert" or "AddRange" or "InsertRange")
                {
                    if (on.Name.Identifier.ValueText.EndsWith("Range"))
                        return null;
                    var value = call.ArgumentList.Arguments.Last().Expression;
                    puts.Add(numbers ? Numbered(new PutObject { Value = value }, list, value) : PutOf(value));
                }
                else if (use.Parent is ElementAccessExpressionSyntax { Parent: AssignmentExpressionSyntax set } at && set.Left == at)
                    return null;
            return puts;
        }

        // Whether a list of a stored list's elements may have one of them twice, where `line` puts it in the place of that list.
        bool HasTwice(ILocalSymbol kept, ExpressionSyntax list, SyntaxNode line)
        {
            if (kept.DeclaringSyntaxReferences[0].GetSyntax().FirstAncestorOrSelf<StatementSyntax>() is not StatementSyntax made)
                return true;
            var last = line.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault(s => s.Parent == made.Parent);
            if (last == null)
                return true;
            var lines = LinesOf(made).Where(s => s.SpanStart >= made.SpanStart && s.SpanStart < last.SpanStart).ToList();
            if (PutsIn(kept, list, lines) is not List<PutObject> puts)
                return true;
            var events = DataEvents(made.Ancestors().OfType<MemberDeclarationSyntax>().First()).Where(e => e.Node.SpanStart >= made.SpanStart && e.Node.SpanStart < last.SpanStart).ToList();
            for (int i = 0; i < puts.Count; i++)
                for (int j = i; j < puts.Count; j++)
                    if (i == j ? LoopsOf(puts[i].Value, made.Parent).Any(loop => loop != puts[i].Turn) : MayBeOne(puts[i], puts[j], made.Parent, lines, events))
                        return true;
            return false;
        }

        // ---- Which object is put ----

        PutObject PutOf(ExpressionSyntax value)
        {
            var put = new PutObject { Value = value };
            var at = Strip(value);
            for (int guard = 0; guard < 16; guard++)
            {
                if (at is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local)
                {
                    put.Names.Add(local.Name);
                    if (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop)
                    {
                        var tests = new List<LambdaExpressionSyntax>();
                        put.List = LoopedPlace(loop, model, tests);
                        if (loop.Statement.Span.Contains(value.Span))
                            put.Turn = loop;
                        foreach (var test in tests)
                            Asks(put, test);
                    }
                    else if (!Reassigned(local) && FoundList(local, model) == null && BoundTo(local) is ExpressionSyntax bound && IsPlace(bound))
                    {
                        at = bound;
                        continue;
                    }
                }
                else if (at is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1)
                {
                    Numbered(put, Strip(element.Expression), element.ArgumentList.Arguments[0].Expression);
                    at = Strip(element.Expression);
                    continue;
                }
                else if (at is MemberAccessExpressionSyntax part && !(model.GetSymbolInfo(part).Symbol is IMethodSymbol) && !(part.Expression is ThisExpressionSyntax))
                {
                    at = Strip(part.Expression);
                    continue;
                }
                else if (at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call && KeepsElements(on.Name.Identifier.ValueText) || (at as BaseObjectCreationExpressionSyntax) is { } copy && CopiedList(copy) != null)
                {
                    if (at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } } where && LambdaOf(where) is LambdaExpressionSyntax test)
                        Asks(put, test);
                    at = at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax from } ? Strip(from.Expression) : CopiedList(at);
                    continue;
                }
                break;
            }
            put.List ??= Strip(FirstOf(value));
            // The branches it is put in
            foreach (var test in value.Ancestors().TakeWhile(a => !(a is MemberDeclarationSyntax)).OfType<IfStatementSyntax>())
                if (!test.Condition.Span.Contains(value.Span))
                    put.Tests.Add(new PutTest { Of = test.Condition, Not = test.Else != null && test.Else.Span.Contains(value.Span), Names = put.Names, Elements = put.Elements.Select(e => e.List + "[" + e.At + "]").ToList() });
            return put;
        }

        static void Asks(PutObject put, LambdaExpressionSyntax test)
        {
            if (test.ExpressionBody is not ExpressionSyntax of || test.DescendantNodes().OfType<ParameterSyntax>().FirstOrDefault() is not ParameterSyntax each)
                return;
            // (`Enumerable.Range(0, items.Count).Where(at => items[at].count < 3)`)
            var name = each.Identifier.ValueText;
            var asked = new PutTest { Of = of, Names = new HashSet<string> { name } };
            asked.Elements.AddRange(of.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().Where(e => e.ArgumentList.Arguments.Count == 1 && e.ArgumentList.Arguments[0].ToString() == name).Select(e => e.Expression + "[_]").Distinct());
            put.Tests.Add(asked);
        }

        // Where a chain starts: `bag` of `bag.Where(...).ToList()`.
        ExpressionSyntax FirstOf(ExpressionSyntax value)
        {
            for (value = Strip(value); ; value = Strip(value))
                if (value is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } && KeepsElements(on.Name.Identifier.ValueText))
                    value = on.Expression;
                else if (value is BaseObjectCreationExpressionSyntax && CopiedList(value) is ExpressionSyntax of)
                    value = of;
                else
                    return value;
        }

        // ...of the element `at` of a list.
        PutObject Numbered(PutObject put, ExpressionSyntax list, ExpressionSyntax at)
        {
            at = Strip(at);
            put.Elements.Add((list, at));
            if (put.Turn == null && at is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol number && CountedBy(number, put.Value) is StatementSyntax loop)
            {
                put.Turn = loop;
                put.List = list;
                put.Names.Add(number.Name);
                // (`foreach (var at in Enumerable.Range(0, items.Count).Where(at => items[at].count < 3))`)
                if (loop is ForEachStatementSyntax over)
                    for (var from = Strip(over.Expression); from is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call; from = Strip(on.Expression))
                        if (on.Name.Identifier.ValueText == "Where" && LambdaOf(call) is LambdaExpressionSyntax test)
                            Asks(put, test);
            }
            return put;
        }

        // The loop around `value` that counts a number one way, so that each of its turns has another. Null for none.
        StatementSyntax CountedBy(ILocalSymbol number, SyntaxNode value)
        {
            var declared = number.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (declared is ForEachStatementSyntax each)
            {
                var from = Strip(each.Expression);
                while (from is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } && KeepsElements(on.Name.Identifier.ValueText))
                    from = Strip(on.Expression);
                return each.Statement.Span.Contains(value.Span) && from is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Range" } } } } range && model.GetSymbolInfo(range).Symbol is IMethodSymbol method && IsLinq(method) ? each : null;
            }
            bool writes(ExpressionSyntax place) => Same(model.GetSymbolInfo(Strip(place)).Symbol, number);
            var loop = value.Ancestors().OfType<StatementSyntax>().FirstOrDefault(a => IsLoop(a) && Writes(a).Any(writes));
            if (loop == null || Writes(loop).Count(writes) != 1)
                return null;
            var step = Writing(Writes(loop).First(writes));
            if (!(step is PostfixUnaryExpressionSyntax || step is PrefixUnaryExpressionSyntax || step is AssignmentExpressionSyntax { Right: LiteralExpressionSyntax { Token: { Value: int by } } } set && by > 0 && (set.IsKind(SyntaxKind.AddAssignmentExpression) || set.IsKind(SyntaxKind.SubtractAssignmentExpression))))
                return null;
            if (loop is ForStatementSyntax counted && counted.Incrementors.Any(i => i == step))
                return counted.Statement.Span.Contains(value.Span) ? loop : null;
            // `while (i < items.Count) { ...; i++; }`
            return step.Parent is ExpressionStatementSyntax { Parent: BlockSyntax body } && body.Parent == loop && value.SpanStart < step.SpanStart
                && !body.DescendantNodes().Any(n => n is ContinueStatementSyntax && n.Ancestors().First(IsLoop) == loop) ? loop : null;
        }

        // ---- Whether another has it too ----

        // Where `lines` name an object that is in `place` as one, or a list that has it: not to read a number or a text of it.
        List<PutObject> OthersIn(List<StatementSyntax> lines, PutObject put, ExpressionSyntax place)
        {
            var found = new List<PutObject>();
            var types = DataIn(model.GetTypeInfo(put.Value).Type).Where(IsChanged).ToList();
            var path = PathOf(put.Value) ?? PathOf(place);
            foreach (var id in lines.SelectMany(line => line.Under<IdentifierNameSyntax>()))
            {
                if (id.Parent is MemberAccessExpressionSyntax { Expression: not ThisExpressionSyntax } named && named.Name == id || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol or IFieldSymbol or IPropertySymbol or IParameterSymbol))
                    continue;
                ExpressionSyntax whole = id;
                while (whole.Parent is ExpressionSyntax up && (up is MemberAccessExpressionSyntax on && (on.Expression == whole || whole == id) || up is ElementAccessExpressionSyntax at && at.Expression == whole || up is InvocationExpressionSyntax call && call.Expression == whole
                    || up is ParenthesizedExpressionSyntax || up is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression)))
                    whole = up;
                if (whole.Span.Contains(put.Value.Span) || put.Value.Span.Contains(whole.Span) || !(model.GetTypeInfo(whole).Type is ITypeSymbol type) || !DataIn(type).Any(has => types.Any(of => Related(has, of))))
                    continue;
                SyntaxNode around = whole.Parent;
                if (around is ForEachStatementSyntax loop && loop.Expression == whole || around is AssignmentExpressionSyntax set && set.Left == whole || around is BinaryExpressionSyntax two && (IsNull(two.Left) || IsNull(two.Right)) || around is IsPatternExpressionSyntax
                    || around is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax v } && (put.Names.Contains(v.Identifier.ValueText) && v.Span.End < put.Value.SpanStart || ReadWhileSame(v))
                    || around is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax } } handed && IsDataClass(type) && ParameterOf(handed) is IParameterSymbol p && (p.DeclaringSyntaxReferences.Length > 0 ? ParameterStored(p) == null : p.ContainingSymbol.Name is "Remove" or "Contains" or "IndexOf"))
                    continue;
                var other = PutOf(whole);
                if (path != null && PathOf(whole) is List<ISymbol> its && its.Zip(path, (a, b) => a == null ? b == null : Same(a, b)).Any(same => !same))
                    continue; // Another place
                found.Add(other);
            }
            return found;
        }

        // Whether a local is only read for values, before any line can have changed what it is a copy of: `var it = bag[0]; ... it.count`.
        bool ReadWhileSame(VariableDeclaratorSyntax v)
        {
            if (!(model.GetDeclaredSymbol(v) is ILocalSymbol { Type: INamedTypeSymbol type } local) || !IsDataClass(type) || Reassigned(local))
                return false;
            var events = DataEvents(v.Ancestors().OfType<MemberDeclarationSyntax>().First()).Where(e => MayChange(e, type.OriginalDefinition)).ToList();
            return NamesOf(local, v).All(use => ReadOnly(use) && !events.Any(e => MayComeBefore(e.Node, v, use)));
        }

        // The fields on the way to a place, from the first, by the places its locals name; null for each element.
        List<ISymbol> PathOf(ExpressionSyntax value)
        {
            var path = new List<ISymbol>();
            var at = FirstOf(value);
            if (at != Strip(value) && model.GetTypeInfo(value).Type is ITypeSymbol type && !IsShared(type))
                return null;
            for (int guard = 0; guard < 64; guard++)
                switch (Unthis(at))
                {
                    case ElementAccessExpressionSyntax element:
                        path.Insert(0, null);
                        at = Strip(element.Expression);
                        break;
                    case MemberAccessExpressionSyntax part when model.GetSymbolInfo(part).Symbol is IFieldSymbol or IPropertySymbol:
                        path.Insert(0, model.GetSymbolInfo(part).Symbol);
                        at = Strip(part.Expression);
                        break;
                    case IdentifierNameSyntax id when model.GetSymbolInfo(id).Symbol is ILocalSymbol local && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode declared:
                        if (declared is ForEachStatementSyntax loop)
                        {
                            path.Insert(0, null);
                            at = FirstOf(LoopedPlace(loop, model));
                        }
                        else if (FoundList(local, model) is ExpressionSyntax list)
                        {
                            path.Insert(0, null);
                            at = list;
                        }
                        else if (!Reassigned(local) && BoundTo(local) is ExpressionSyntax bound && !(bound is BaseObjectCreationExpressionSyntax && CopiedList(bound) == null))
                            at = FirstOf(bound);
                        else
                            return null; // (One of the code's own, or that may be any)
                        break;
                    case IdentifierNameSyntax id when model.GetSymbolInfo(id).Symbol is IFieldSymbol or IPropertySymbol or IParameterSymbol:
                        path.Insert(0, model.GetSymbolInfo(id).Symbol);
                        return path;
                    default:
                        return null;
                }
            return null;
        }

        // Whether two puts may be of one object, as `lines` of a block run.
        bool MayBeOne(PutObject a, PutObject b, SyntaxNode block, List<StatementSyntax> lines, List<DataEvent> events)
        {
            // `bag[0]` and `bag[1]`
            if (a.Elements.Any(x => b.Elements.Any(y => SamePlace(x.List, y.List) && x.At is LiteralExpressionSyntax one && y.At is LiteralExpressionSyntax two && one.Token.ValueText != two.Token.ValueText)))
                return false;
            if (LoopsOf(a.Value, block).Any(loop => loop != a.Turn) || LoopsOf(b.Value, block).Any(loop => loop != b.Turn))
                return true;
            var (first, second) = a.Value.SpanStart < b.Value.SpanStart ? (a, b) : (b, a);
            if (a.Turn == b.Turn && RunsOnlyOne(first.Value, second.Value, a.Turn))
                return false;
            return !a.Tests.Any(p => b.Tests.Any(q => Opposite(p, q) && Holds(p, lines, events) && Holds(q, lines, events)));
        }

        // Whether only one of two lines runs, as opposite tests are asked before them: `if (n < 3) low.Add(it); if (n >= 3) more.Add(it);`.
        bool AskedApart(SyntaxNode first, SyntaxNode second)
        {
            var block = first.Ancestors().FirstOrDefault(a => a is BlockSyntax && a.Span.Contains(second.Span));
            var (at, to) = block == null ? (null, null) : (first.Ancestors().OfType<StatementSyntax>().FirstOrDefault(s => s.Parent == block), second.AncestorsAndSelf().OfType<StatementSyntax>().FirstOrDefault(s => s.Parent == block));
            if (at == null || to == null || at == to || LoopsOf(first, block).Any() || LoopsOf(second, block).Any())
                return false;
            var lines = LinesOf(at).Where(s => s.SpanStart >= at.SpanStart && s.SpanStart < to.SpanStart).ToList();
            var events = DataEvents(block.Ancestors().OfType<MemberDeclarationSyntax>().First()).Where(e => e.Node.SpanStart >= at.SpanStart && e.Node.SpanStart < second.SpanStart).ToList();
            List<PutTest> asked(SyntaxNode node) => node.Ancestors().TakeWhile(a => a != block).OfType<IfStatementSyntax>().Where(test => !test.Condition.Span.Contains(node.Span))
                .Select(test => new PutTest { Of = test.Condition, Not = test.Else != null && test.Else.Span.Contains(node.Span), Names = new HashSet<string>() }).ToList();
            var tests = asked(second);
            return asked(first).Any(p => tests.Any(q => Opposite(p, q) && Holds(p, lines, events) && Holds(q, lines, events)));
        }

        // Whether `second` never runs once `first` has, in one turn of `turn` where they are in one.
        static bool RunsOnlyOne(SyntaxNode first, SyntaxNode second, StatementSyntax turn) =>
            RunsApart(first, second) || turn != null && first.Ancestors().TakeWhile(a => a != turn).OfType<BlockSyntax>().Any(block => !block.Span.Contains(second.Span) && block.SpanStart < second.SpanStart
                && block.Statements.Last() is StatementSyntax last && (last is ContinueStatementSyntax || last is BreakStatementSyntax && !last.Ancestors().TakeWhile(a => a != turn).Any(a => a is SwitchStatementSyntax)) && last.Ancestors().First(IsLoop) == turn);

        // Whether nothing passes both of two tests: `item.count < 3` and `item.count >= 3`.
        static bool Opposite(PutTest a, PutTest b)
        {
            (ExpressionSyntax Of, bool Not) bare(PutTest test)
            {
                var of = Strip(test.Of);
                bool not = test.Not;
                for (; of is PrefixUnaryExpressionSyntax u && u.IsKind(SyntaxKind.LogicalNotExpression); not = !not)
                    of = Strip(u.Operand);
                return (of, not);
            }
            static string text(ExpressionSyntax e, PutTest test)
            {
                string said = string.Concat(e.DescendantTokens().Select(token => token.Parent is IdentifierNameSyntax id && !(id.Parent is MemberAccessExpressionSyntax on && on.Name == id) && test.Names.Contains(token.ValueText) ? "_" : token.Text));
                foreach (var element in test.Elements)
                    said = said.Replace(string.Concat(SyntaxFactory.ParseExpression(element).DescendantTokens().Select(token => test.Names.Contains(token.ValueText) ? "_" : token.Text)), "_");
                return said;
            }
            var (p, q) = (bare(a), bare(b));
            if (p.Not || q.Not)
                return p.Not != q.Not && text(p.Of, a) == text(q.Of, b);
            return p.Of is BinaryExpressionSyntax one && q.Of is BinaryExpressionSyntax two && Opposite(one.Kind()) is string sign && sign == two.OperatorToken.Text && text(one.Left, a) == text(two.Left, b) && text(one.Right, a) == text(two.Right, b);
        }

        // Whether a test is answered the same all through `lines`: nothing there changes what it reads.
        bool Holds(PutTest test, List<StatementSyntax> lines, List<DataEvent> events)
        {
            if (!Calm(test.Of) && !ChainQuiet(test.Of, lambdas: true))
                return false;
            var read = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var name in test.Of.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                switch (model.GetSymbolInfo(name).Symbol)
                {
                    case ILocalSymbol local when !test.Names.Contains(local.Name) && lines.Any(line => line.Span.Contains(local.DeclaringSyntaxReferences[0].Span)):
                        return false; // (Another one each time)
                    case IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } }:
                        return false;
                    case ISymbol symbol:
                        read.Add(symbol.OriginalDefinition);
                        break;
                }
            return !events.Any(e => KnownOf(e) is not DataEvent known || known.Whole.Concat(known.Grown).Concat(known.Fields).Any(s => read.Contains(s.OriginalDefinition))
                || known.AnyField && read.Any(s => s.ContainingType is INamedTypeSymbol owner && known.Of.Any(of => Same(of, owner.OriginalDefinition))));
        }
    }
}
