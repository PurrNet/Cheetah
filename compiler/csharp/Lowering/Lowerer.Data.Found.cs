// A local of the game's data that names one of a list's elements, or none:
//
//     Drop best = null;
//     foreach (Drop drop in drops) if (best == null || drop.weight > best.weight) best = drop;
//     if (best != null) best.weight--;
//
// In C# the local is the object in the list. The simulation keeps the element in the list and the local is its place
// there, an int that is -1 where it names none: `if (bestAt < 0 || drops[dropAt].weight > drops[bestAt].weight) bestAt =
// dropAt;`. So is one that is searched for (`drops.Find(...)`, `drops.Where(...).OrderBy(...).FirstOrDefault()`): the
// loop finds the place. Everything the local is given has to be of one list, and the list may not move under it, as for
// any name of a place (AliasSteady, Lowerer.Data.Changed.cs). Where it may, and two names are one object
// (Lowerer.Sharing.cs), the local is the object or nothing, `Row? best`, and is read as `best!`.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The list each such local names an element of; null for a local that is none
        readonly Dictionary<ISymbol, ExpressionSyntax> foundLists = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // ...and those tested for `null`, given another later, compared or looked for, which only a place can be
        readonly HashSet<ISymbol> foundAsked = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Whether a local is written as its place: one a search gives that is only read, and before anything changes what
        // it is, is a copy (ChainDeclared), and its list may move.
        bool IsFound(ILocalSymbol local)
        {
            if (FoundList(local, model) == null || foundAsked.Contains(local))
                return FoundList(local, model) != null;
            if (!foundKept.TryGetValue(local, out bool kept))
                foundKept[local] = kept = IsChanged(local.Type) && (!(BoundTo(local) is InvocationExpressionSyntax) || FirstThrough(local) != null || ReadStale(local) != null);
            return kept;
        }

        readonly Dictionary<ISymbol, bool> foundKept = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // The names taken for their places, a method's each
        readonly Dictionary<SyntaxNode, HashSet<string>> foundTaken = new Dictionary<SyntaxNode, HashSet<string>>();

        // The list a local names an element of, or none of. Null where it isn't such a local: one that is only ever
        // what it is declared with, a place, is that place's name (DataLocal).
        ExpressionSyntax FoundList(ILocalSymbol local, CachedModel m)
        {
            if (local == null || !IsDataClass(local.Type) || IsNulled(local.Type)) // (one that may be none is the object, or none: Lowerer.Nulls.cs)
                return null;
            if (foundLists.TryGetValue(local, out var known))
                return known;
            foundLists[local] = null; // (asked again while it is worked out: `a = b; b = a;`)
            var saved = model;
            model = m;
            try
            {
                return foundLists[local] = WorkOutFound(local);
            }
            finally
            {
                model = saved;
            }
        }

        ExpressionSyntax WorkOutFound(ILocalSymbol local)
        {
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax v) || !(v.Parent?.Parent is LocalDeclarationStatementSyntax))
                return null;
            var given = new List<ExpressionSyntax>();
            bool asked = v.Initializer == null || IsNull(v.Initializer.Value) || Strip(v.Initializer.Value) is ConditionalExpressionSyntax || FoundCall(v.Initializer.Value) != null, tested = false, compared = false;
            if (v.Initializer != null)
                given.Add(v.Initializer.Value);
            foreach (var id in NamesOf(local, v))
            {
                SyntaxNode at = id;
                while (at.Parent is ParenthesizedExpressionSyntax)
                    at = at.Parent;
                switch (at.Parent)
                {
                    case AssignmentExpressionSyntax set when set.Left == at:
                        if (!set.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(set.Parent is ExpressionStatementSyntax))
                            return null;
                        given.Add(set.Right);
                        asked = true;
                        break;
                    case ArgumentSyntax handed when !handed.RefKindKeyword.IsKind(SyntaxKind.None):
                        return null;
                    case BinaryExpressionSyntax b when (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) && (IsNull(b.Left) || IsNull(b.Right)):
                    case IsPatternExpressionSyntax _:
                        tested = true;
                        break;
                    case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                    case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "IndexOf" or "Remove" } } } } } }:
                        compared = true;
                        break;
                }
            }
            if (!asked)
                return null;
            if (tested || compared || given.Count > (v.Initializer != null ? 1 : 0))
                foundAsked.Add(local);
            ExpressionSyntax list = null;
            foreach (var value in given)
                if (!OfOneList(value, ref list, tested, v))
                    return null;
            // The list is named where the local is read, so what names the list is known where the local is
            if (list == null || !IsPlace(list) || !Calm(list) || !IsPlainIndex(list) || !IsCollection(model.GetTypeInfo(list).Type, "List") && RankOf(model.GetTypeInfo(list).Type) != 1)
                return null;
            foreach (var name in list.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
                if (model.GetSymbolInfo(name).Symbol is ILocalSymbol within && within.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode declared && declared.SpanStart > v.SpanStart)
                    return null;
            return list;
        }

        // Where a local is named, its declaration apart.
        List<IdentifierNameSyntax> NamesOf(ISymbol local, SyntaxNode declared) =>
            declared.Ancestors().OfType<MemberDeclarationSyntax>().First().Under<IdentifierNameSyntax>()
                .Where(id => id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local)).ToList();

        // Whether a value is nothing, or an element of the one list. An array's `slots[i]` can be `null` in C#, which no
        // value here is, so one whose local is tested is none.
        bool OfOneList(ExpressionSyntax value, ref ExpressionSyntax list, bool tested, SyntaxNode at)
        {
            value = Strip(value);
            if (IsNull(value) || value.IsKind(SyntaxKind.DefaultLiteralExpression))
                return true;
            if (value is ConditionalExpressionSyntax either)
                return OfOneList(either.WhenTrue, ref list, tested, at) && OfOneList(either.WhenFalse, ref list, tested, at);
            ExpressionSyntax of = null;
            if (value is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1 && !(tested && IsArray(element.Expression)))
                of = Strip(element.Expression);
            else if (value is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol other)
                of = other.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop ? LoopedPlace(loop, model) : FoundList(other, model);
            else if (FoundCall(value) is FoundSearch search)
                of = search.List;
            if (of == null || list != null && !SamePlace(list, of))
                return false;
            list ??= of;
            return true;
        }

        // ---- A search ----

        sealed class FoundSearch
        {
            public ExpressionSyntax List;
            public readonly List<LambdaExpressionSyntax> Tests = new List<LambdaExpressionSyntax>();
            public readonly List<(LambdaExpressionSyntax Key, bool Down, SyntaxNode Step)> Keys = new List<(LambdaExpressionSyntax, bool, SyntaxNode)>();
            public bool Last;
            public ExpressionSyntax Index;              // `list.ElementAtOrDefault(i)`: the number it is at
        }

        // `list.Find(f)`, `list.Where(f).FirstOrDefault()`, `list.OrderBy(k).ThenBy(j).First()`, `list.MinBy(k)`: what it
        // looks for. Null for any other expression.
        FoundSearch FoundCall(ExpressionSyntax e)
        {
            if (!(Strip(e) is InvocationExpressionSyntax end) || !(model.GetSymbolInfo(end).Symbol is IMethodSymbol method) || !(end.Expression is MemberAccessExpressionSyntax on))
                return null;
            var search = new FoundSearch();
            bool linq = IsLinq(method) && method.ReducedFrom != null;
            int count = end.ArgumentList.Arguments.Count;
            if (count == 1 && linq && method.Name == "ElementAtOrDefault")
            {
                search.List = Strip(on.Expression);
                search.Index = end.ArgumentList.Arguments[0].Expression;
                return Strip(search.Index).IsKind(SyntaxKind.IndexExpression) || !IsPlace(search.List) ? null : search;
            }
            var lambda = count == 1 ? OneExpression(end) : null;
            if (count > 1 || count == 1 && lambda == null)
                return null;
            if (linq && method.Name is "FirstOrDefault" or "First" or "Single" or "SingleOrDefault" or "LastOrDefault" or "Last" || IsCollection(method.ContainingType, "List") && method.Name is "Find" or "FindLast")
            {
                search.Last = method.Name is "LastOrDefault" or "Last" or "FindLast";
                if (lambda != null)
                    search.Tests.Add(lambda);
            }
            else if (linq && method.Name is "MinBy" or "MaxBy" && lambda != null)
                search.Keys.Add((lambda, method.Name == "MaxBy", end));
            else
                return null;
            bool sorted = search.Keys.Count > 0;
            var at = Strip(on.Expression);
            while (at is InvocationExpressionSyntax step && step.Expression is MemberAccessExpressionSyntax before && model.GetSymbolInfo(step).Symbol is IMethodSymbol linked && IsLinq(linked) && linked.ReducedFrom != null)
            {
                if (!(OneExpression(step) is LambdaExpressionSyntax asked))
                    return null;
                if (linked.Name == "Where")
                    search.Tests.Insert(0, asked);
                else if (!sorted && linked.Name is "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending")
                {
                    search.Keys.Insert(0, (asked, linked.Name.EndsWith("Descending", System.StringComparison.Ordinal), step));
                    // A sort before this one is of what this one leaves equal: another chain
                    sorted = !IsThen(linked.Name);
                }
                else
                    return null;
                at = Strip(before.Expression);
            }
            if (search.Keys.Count > 0 && !sorted)
                return null;
            // C# asks every test before it works out a key, and here each is asked as its element is reached
            if (!search.Keys.All(key => ChainQuiet(key.Key.ExpressionBody, lambdas: true)) || search.Keys.Count > 0 && !search.Tests.All(test => ChainQuiet(test.ExpressionBody, lambdas: true)))
                return null;
            search.List = at;
            return search;
        }

        LambdaExpressionSyntax OneExpression(InvocationExpressionSyntax call) =>
            LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: not null } lambda && ParameterOf(lambda, model) != null ? lambda : null;

        // ---- The statements ----

        // (`inner`: one of a loop's own, whose name the next loop may have)
        string FoundName(SyntaxNode at, string wanted, bool inner = false)
        {
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            if (!foundTaken.TryGetValue(member, out var taken))
                foundTaken[member] = taken = new HashSet<string>();
            return Unused(at, wanted, inner ? new HashSet<string>(taken) : taken);
        }

        // The locals a statement gives an element or none, with what each is given: null for any other statement.
        List<(ILocalSymbol Local, ExpressionSyntax Value, SyntaxNode At)> FoundGiven(StatementSyntax s)
        {
            switch (s)
            {
                case LocalDeclarationStatementSyntax d when d.Declaration.Variables.All(v => model.GetDeclaredSymbol(v) is ILocalSymbol local && IsFound(local)):
                    return d.Declaration.Variables.Select(v => ((ILocalSymbol)model.GetDeclaredSymbol(v), v.Initializer?.Value, (SyntaxNode)v)).ToList();
                case ExpressionStatementSyntax e when e.Expression is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is IdentifierNameSyntax id
                    && model.GetSymbolInfo(id).Symbol is ILocalSymbol given && IsFound(given):
                    return new List<(ILocalSymbol, ExpressionSyntax, SyntaxNode)> { (given, set.Right, set) };
            }
            return null;
        }

        // `drops.Remove(best);`: the place it takes out
        ILocalSymbol FoundRemoved(StatementSyntax s) =>
            s is ExpressionStatementSyntax e && Strip(e.Expression) is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on && on.Name.Identifier.ValueText == "Remove"
                ? FoundAsked(call) : null;

        // The local a call asks its own list about: `drops.IndexOf(best)`, `Array.IndexOf(drops, best)`, `drops.Remove(best)`
        ILocalSymbol FoundAsked(InvocationExpressionSyntax call) =>
            ListAndObject(call) is var (list, of) && FoundNamed(of) is ILocalSymbol local && SamePlace(list, ListOf(local)) ? local : null;

        // ...of any list, where the local is the object itself
        ILocalSymbol FoundObject(ExpressionSyntax e) =>
            foundObjects.Count > 0 && Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && foundObjects.Contains(local) ? local : null;

        // The list and the object of a call that finds one in the other. Null for any other call.
        (ExpressionSyntax List, ExpressionSyntax Of)? ListAndObject(InvocationExpressionSyntax call)
        {
            var args = call.ArgumentList.Arguments;
            if (!(call.Expression is MemberAccessExpressionSyntax on) || args.Count == 0 || args.Count > 2 || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            return args.Count == 1 && IsCollection(method.ContainingType, "List") ? (on.Expression, args[0].Expression)
                : args.Count == 2 && method.Name == "IndexOf" && method.ContainingType?.SpecialType == SpecialType.System_Array ? (args[0].Expression, args[1].Expression) : null;
        }

        // How C# asks a list, or an array, for the place of one of its objects: what goes before the object, and after it
        (string Before, string After) AskingPlace(ExpressionSyntax list) =>
            IsArray(list) ? ("global::System.Array.IndexOf(" + list + ", ", ")") : (list + ".IndexOf(", ")");

        ExpressionSyntax ListOf(ILocalSymbol local) => dataLoops.TryGetValue(local, out var loop) ? loop.Source : null;

        // A local whose place in its list is a number here: one found, or a loop's element
        ILocalSymbol FoundNamed(ExpressionSyntax e) =>
            Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && dataLoops.ContainsKey(local) ? local : null;

        bool FoundStatement(StatementSyntax s, int depth)
        {
            if (FoundRemoved(s) is null && FoundObjectRemoved(s) is var (from, one))
            {
                Line(depth, "if (" + one.Name + " != null) " + Listed(from) + ".Remove(" + one.Name + "!);");
                return true;
            }
            if (FoundRemoved(s) is ILocalSymbol removed)
            {
                string at = dataLoops[removed].Number;
                Line(depth, "if (" + at + " >= 0) " + Listed(ListOf(removed)) + ".RemoveAt(" + at + ");");
                return true;
            }
            var all = FoundGiven(s);
            if (all == null)
                return false;
            foreach (var (local, value, node) in all)
                FoundWrite(local, value, node, depth);
            return true;
        }

        void FoundWrite(ILocalSymbol local, ExpressionSyntax value, SyntaxNode node, int depth)
        {
            var list = FoundList(local, model);
            bool declares = node is VariableDeclaratorSyntax;
            if (declares && IsFoundObject(local))
                foundObjects.Add(local);
            else if (declares)
            {
                dataLoops[local] = new DataLoopOf { Source = list, Number = FoundName(node, local.Name + "At") };
                FoundSteady(local, (VariableDeclaratorSyntax)node, list);
            }
            if (foundObjects.Contains(local))
            {
                string given = value == null ? "null" : FoundThing(value);
                if (given == null)
                {
                    string at = FoundName(node, local.Name + "At");
                    FoundLines(local, FoundCall(value), at, declares: true, node, depth);
                    given = at + " < 0 ? null : " + Listed(list) + "[" + at + "]";
                }
                Line(depth, (declares ? "mut " + TypeName(local.Type, node) + "? " : "") + local.Name + " = " + given + ";");
                return;
            }
            string number = dataLoops[local].Number;
            if (value == null || FoundCall(value) is not FoundSearch search)
            {
                string place = value == null ? "-1" : FoundPlace(value);
                Line(depth, (declares ? Reassigned(local) ? "mut int " : "int " : "") + number + " = " + place + ";");
                return;
            }
            // Found in a number of its own where what is looked for is told by the one before
            bool told = !declares && value.Under<IdentifierNameSyntax>().Any(id => Same(model.GetSymbolInfo(id).Symbol, local));
            string into = told ? FoundName(node, local.Name + "Next") : number;
            FoundLines(local, search, into, declares || told, node, depth);
            if (told)
                Line(depth, number + " = " + into + ";");
        }

        // The place a value is at.
        string FoundPlace(ExpressionSyntax value)
        {
            value = Strip(value);
            switch (value)
            {
                case ConditionalExpressionSyntax either:
                    return Condition(either.Condition) + " ? " + FoundPlace(either.WhenTrue) + " : " + FoundPlace(either.WhenFalse);
                case ElementAccessExpressionSyntax element:
                {
                    var index = element.ArgumentList.Arguments[0].Expression;
                    return index is PrefixUnaryExpressionSyntax end && end.IsKind(SyntaxKind.IndexExpression) ? CountedBack(Listed(element.Expression) + ".count", end.Operand) : Expression(index);
                }
                case IdentifierNameSyntax _ when FoundNamed(value) is ILocalSymbol other:
                    return dataLoops[other].Number;
            }
            return "-1";
        }

        // The object a value is, or `null`. Null for a search.
        string FoundThing(ExpressionSyntax value)
        {
            value = Strip(value);
            switch (value)
            {
                case ConditionalExpressionSyntax either:
                    return Condition(either.Condition) + " ? " + FoundThing(either.WhenTrue) + " : " + FoundThing(either.WhenFalse);
                case ElementAccessExpressionSyntax element:
                    return Listed(element.Expression) + "[" + FoundPlace(value) + "]";
                case IdentifierNameSyntax _ when FoundObject(value) is ILocalSymbol same:
                    return same.Name;
                case IdentifierNameSyntax _ when FoundNamed(value) is ILocalSymbol other:
                    return (IsFound(other) ? dataLoops[other].Number + " < 0 ? null : " : "") + Listed(ListOf(other)) + "[" + dataLoops[other].Number + "]";
            }
            return FoundCall(value) != null ? null : "null";
        }

        void FoundLines(ILocalSymbol local, FoundSearch search, string into, bool declares, SyntaxNode at, int depth)
        {
            string list = Listed(search.List);
            if (search.Index != null)
            {
                // (`Named_At(3)` gives one of the list or none: Lowerer.ReadAs.None.cs)
                bool sure = Strip(search.Index) is InvocationExpressionSyntax asked && model.GetSymbolInfo(asked).Symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary } by && by.Name.EndsWith(NumberSuffix, System.StringComparison.Ordinal) && sentMessages != null && sentMessages.Trees.ContainsKey(asked.SyntaxTree);
                Line(depth, (!declares ? "" : sure && !Reassigned(local) ? "int " : "mut int ") + into + " = " + Expression(search.Index) + ";");
                if (sure)
                    return;
                Line(depth, "if (" + into + " >= " + list + ".count) " + into + " = -1;");
                return;
            }
            Line(depth, (declares ? "mut int " : "") + into + " = -1;");
            var first = search.Tests.Concat(search.Keys.Select(k => k.Key)).FirstOrDefault();
            string i = FoundName(at, (first == null ? "each" : ParameterOf(first, model).Name) + "At", inner: true);
            var keys = new List<(string Row, string Best, bool Least, ITypeSymbol Type)>();
            foreach (var (key, down, step) in search.Keys)
            {
                var type = model.GetTypeInfo(key.ExpressionBody).Type;
                if (!SortKey(step, type))
                    return;
                string of = FoundName(at, local.Name + "Key");
                string row = FoundName(at, keys.Count == 0 ? "key" : "key" + (keys.Count + 1), inner: true);
                for (int n = keys.Count + 2; keys.Any(k => k.Row == row); n++)
                    row = FoundName(at, "key" + n, inner: true);
                keys.Add((row, of, down == search.Last, type));
                Line(depth, "mut " + TypeName(type, at) + " " + of + " = default;");
            }
            // (the last of equal keys, for `Last`, is found going forward: the later of two that are the same)
            bool back = search.Last && keys.Count == 0;
            Line(depth, back ? "for (int " + i + " = " + list + ".count - 1; " + i + " >= 0; " + i + "--)" : "for (int " + i + " = 0; " + i + " < " + list + ".count; " + i + "++)");
            Line(depth, "{");
            foreach (var test in search.Tests)
                Line(depth + 1, "if (" + Not(AskedOf(test, list + "[" + i + "]", depth + 1, Condition)) + ") continue;");
            for (int k = 0; k < keys.Count; k++)
                Line(depth + 1, TypeName(keys[k].Type, at) + " " + keys[k].Row + " = " + AskedOf(search.Keys[k].Key, list + "[" + i + "]", depth + 1, Expression) + ";");
            if (keys.Count > 0)
            {
                string better(int k) => Precedes(keys[k].Row, keys[k].Best, keys[k].Type, down: !keys[k].Least, orSame: k == keys.Count - 1 && search.Last)
                    + (k == keys.Count - 1 ? "" : " || " + keys[k].Row + " == " + keys[k].Best + " && (" + better(k + 1) + ")");
                Line(depth + 1, "if (" + into + " >= 0 && !(" + better(0) + ")) continue;");
                foreach (var key in keys)
                    Line(depth + 1, key.Best + " = " + key.Row + ";");
            }
            Line(depth + 1, into + " = " + i + ";");
            if (keys.Count == 0)
                Line(depth + 1, "break;");
            Line(depth, "}");
        }

        // What a lambda gives of an element, with the lines that go before it (a chain of its own).
        string AskedOf(LambdaExpressionSyntax lambda, string element, int depth, System.Func<ExpressionSyntax, string> written)
        {
            renamed[ParameterOf(lambda, model)] = element;
            var before = new List<string>();
            string text = WithAhead(lambda.ExpressionBody, before, () => written(lambda.ExpressionBody));
            foreach (var line in before)
                Line(depth, line);
            return text;
        }

        // The list may not move between where the local is given an element and where it is read (PCS0536).
        void FoundSteady(ILocalSymbol local, VariableDeclaratorSyntax v, ExpressionSyntax list)
        {
            if (FoundMoves(local, v, list) is var (at, line))
                RefuseAt(at, "PCS0536", $"Line {line} can change what `{local.Name}` refers to. Finish using `{local.Name}` before that line, or read `{list}` again after it.");
        }

        // ...and the first use that may find it moved, with the line that moves it
        (SyntaxNode At, string Line)? FoundMoves(ILocalSymbol local, VariableDeclaratorSyntax v, ExpressionSyntax list)
        {
            var names = NamesOf(local, v);
            var set = names.Where(id => id.Parent is AssignmentExpressionSyntax a && a.Left == id).ToList();
            var uses = names.Except(set).ToList();
            var events = DataEvents(v.Ancestors().OfType<MemberDeclarationSyntax>().First());
            var given = set.Select(id => (AssignmentExpressionSyntax)id.Parent).Select(a => (At: (SyntaxNode)a, Value: a.Right)).ToList();
            if (v.Initializer != null)
                given.Insert(0, (v, v.Initializer.Value));
            foreach (var (at, value) in given)
                if (!IsNull(value) && Unsteady("`" + local.Name + "`", "", uses, at, list, events) is var (use, said))
                    return (use, said.Substring("Line ".Length).Trim());
            return null;
        }

        // The locals found that are the object itself: what was at its place may be elsewhere when it is read, or what
        // one of those is given to it
        readonly HashSet<ISymbol> foundObjects = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        bool IsFoundObject(ILocalSymbol local)
        {
            if (!SayCopies)
                return false;
            var left = new Queue<ILocalSymbol>();
            var seen = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            left.Enqueue(local);
            while (left.Count > 0)
            {
                var one = left.Dequeue();
                if (!seen.Add(one))
                    continue;
                var v = (VariableDeclaratorSyntax)one.DeclaringSyntaxReferences[0].GetSyntax();
                if (foundObjects.Contains(one) || FoundMoves(one, v, FoundList(one, model)) != null)
                    return true;
                void given(ExpressionSyntax value)
                {
                    if (value != null && Strip(value) is ConditionalExpressionSyntax either)
                    {
                        given(either.WhenTrue);
                        given(either.WhenFalse);
                    }
                    else if (value != null && Strip(value) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol other && IsFound(other))
                        left.Enqueue(other);
                }
                given(v.Initializer?.Value);
                foreach (var id in NamesOf(one, v))
                    if (id.Parent is AssignmentExpressionSyntax set && set.Left == id)
                        given(set.Right);
            }
            return false;
        }

        // `list.Remove(best);` of one that is the object itself
        (ExpressionSyntax List, ILocalSymbol One)? FoundObjectRemoved(StatementSyntax s) =>
            s is ExpressionStatementSyntax e && Strip(e.Expression) is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on && on.Name.Identifier.ValueText == "Remove"
                && ListAndObject(call) is var (list, of) && FoundObject(of) is ILocalSymbol local && !ComparesByValue(local.Type) ? (list, local) : null;

        // Whether a loop's element is given to such a local, or compared with one: the loop goes by number (DataLoop).
        bool FoundIn(ForEachStatementSyntax loop, ILocalSymbol each)
        {
            if (!IsDataClass(each.Type))
                return false;
            foreach (var id in loop.Statement.Under<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText != each.Name || !Same(model.GetSymbolInfo(id).Symbol, each))
                    continue;
                SyntaxNode at = id;
                while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is ConditionalExpressionSyntax either && either.Condition != at)
                    at = at.Parent;
                // Taken out of the list it is in (where the element is the object itself, the list finds it)
                if (!SayCopies && at.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Remove" } } } on, Parent: ExpressionStatementSyntax } } } && SamePlace(on.Expression, LoopedPlace(loop, model)))
                    return true;
                // Asked for its number
                if (!SayCopies && at.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "IndexOf" } } } } call } } && ListAndObject(call) is var (list, of) && of == ((ArgumentSyntax)at.Parent).Expression && SamePlace(list, LoopedPlace(loop, model)))
                    return true;
                var with = at.Parent is AssignmentExpressionSyntax set && set.Right == at ? set.Left
                    : at.Parent is BinaryExpressionSyntax b && (b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression)) ? b.Left == at ? b.Right : b.Left : null;
                if (with != null && Strip(with) is IdentifierNameSyntax other && model.GetSymbolInfo(other).Symbol is ILocalSymbol local && IsFound(local))
                    return true;
            }
            return false;
        }

        // ---- What is asked of one ----

        // `best == null`, `best is not null`, `drop == best`, `drops.IndexOf(best)`: of the numbers. Null for any other.
        string FoundTest(ExpressionSyntax e)
        {
            if (FoundObjectTest(e) is string asked)
                return asked;
            if (dataLoops.Count == 0)
                return null;
            string number(ExpressionSyntax of) => FoundNamed(of) is ILocalSymbol local ? dataLoops[local].Number : null;
            bool found(ExpressionSyntax of) => FoundNamed(of) is ILocalSymbol local && IsFound(local);
            switch (e)
            {
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                {
                    bool same = b.IsKind(SyntaxKind.EqualsExpression);
                    if (IsNull(b.Right) && found(b.Left) || IsNull(b.Left) && found(b.Right))
                        return number(IsNull(b.Right) ? b.Left : b.Right) + (same ? " < 0" : " >= 0");
                    return FoundNamed(b.Left) is ILocalSymbol left && FoundNamed(b.Right) is ILocalSymbol right && (found(b.Left) || found(b.Right)) && SamePlace(ListOf(left), ListOf(right))
                        ? number(b.Left) + (same ? " == " : " != ") + number(b.Right) : null;
                }
                case IsPatternExpressionSyntax tested when found(tested.Expression):
                    return NoneAsked(tested.Pattern) is bool none ? number(tested.Expression) + (none ? " < 0" : " >= 0") : null;
                case InvocationExpressionSyntax call when call.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "IndexOf" } } } && FoundAsked(call) is ILocalSymbol local:
                    return dataLoops[local].Number;
            }
            return null;
        }

        // Whether a pattern asks for none (`is null`) or for any (`is not null`, `is { }`). Null for another.
        static bool? NoneAsked(PatternSyntax pattern) => pattern switch
        {
            ConstantPatternSyntax none when IsNull(none.Expression) => true,
            UnaryPatternSyntax { Pattern: ConstantPatternSyntax none } when IsNull(none.Expression) => false,
            RecursivePatternSyntax { Type: null, Designation: null, PositionalPatternClause: null } any when any.PropertyPatternClause?.Subpatterns.Count == 0 => false,
            _ => null,
        };

        // ...of one that is the object itself, which may be compared with any other object and looked for in any list
        string FoundObjectTest(ExpressionSyntax e)
        {
            if (foundObjects.Count == 0)
                return null;
            switch (e)
            {
                case BinaryExpressionSyntax b when b.IsKind(SyntaxKind.EqualsExpression) || b.IsKind(SyntaxKind.NotEqualsExpression):
                {
                    bool same = b.IsKind(SyntaxKind.EqualsExpression);
                    var (one, other) = FoundObject(b.Left) is ILocalSymbol left ? (left, b.Right) : (FoundObject(b.Right), b.Left);
                    if (one == null)
                        return null;
                    if (IsNull(other))
                        return one.Name + (same ? " == null" : " != null");
                    if (ComparesByValue(one.Type))
                        return null;
                    string found = FoundObject(other) is ILocalSymbol both ? "(" + one.Name + " == null ? " + both.Name + " == null : " + both.Name + " != null && " + one.Name + "! == " + both.Name + "!)"
                        : FoundNamed(other) is ILocalSymbol placed && IsFound(placed) ? "(" + one.Name + " == null ? " + dataLoops[placed].Number + " < 0 : " + dataLoops[placed].Number + " >= 0 && " + one.Name + "! == " + Expression(other) + ")"
                        : Calm(other) ? "(" + one.Name + " != null && " + one.Name + "! == " + Expression(other) + ")" : null;
                    return found == null || same ? found : "!" + found;
                }
                case IsPatternExpressionSyntax asked when FoundObject(asked.Expression) is ILocalSymbol local:
                    return NoneAsked(asked.Pattern) is bool none ? local.Name + (none ? " == null" : " != null") : null;
                case InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "IndexOf" or "Contains" or "Remove" } } } on } call
                    when ListAndObject(call) is var (list, of) && FoundObject(of) is ILocalSymbol local && !ComparesByValue(local.Type):
                {
                    string asks = Listed(list) + "." + on.Name.Identifier.ValueText + "(" + local.Name + "!)";
                    return on.Name.Identifier.ValueText == "IndexOf" ? "(" + local.Name + " == null ? -1 : " + asks + ")" : "(" + local.Name + " != null && " + asks + ")";
                }
            }
            return null;
        }

        // Whether two objects of a class are the same where what they hold is, as its own code says: not the one object
        static bool ComparesByValue(ITypeSymbol type)
        {
            for (var at = type as INamedTypeSymbol; at != null && at.SpecialType != SpecialType.System_Object; at = at.BaseType)
                if (at.IsRecord || at.GetMembers("op_Equality").Any() || at.GetMembers("Equals").Any() || at.AllInterfaces.Any(i => i.Name == "IEquatable"))
                    return true;
            return false;
        }
    }
}
