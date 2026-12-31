// LINQ's GroupBy (and a query's `group ... by`), and Join (a query's `join`), as the loops a person writes.
// A GroupBy is a loop that puts each row in its key's group, then a loop over the groups: the keys in the
// order each is first met, a list of each key's rows in the order they came (.NET's order), and a map from a key to
// its group's place. Groups read for their counts, totals, least and greatest alone keep those and no rows
// (Lowerer.Linq.Group.Kept.cs). What follows the GroupBy is a chain of its own over the groups, each its key (`g.Key`, the keys'
// list at the group's place) and its rows (the rows' list at that place), so `g.Count()` is that list's count and
// `g.Sum(x => x.hp)` a loop over it inside the groups' loop. A sort of the groups sorts their places. A Join is a loop
// over the inner source first, putting each of its rows in its key's list, then a loop inside the chain's over the list
// of each row's key (Lowerer.Linq.Many.cs writes it).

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
        // The groups' loop being written: the lines a chain over a group in its steps' lambdas goes into (a loop
        // inside the groups', before the line that reads it), the chains written there, and each group's key as text,
        // by the text of its rows
        List<string> groupLines;
        HashSet<SyntaxNode> groupMade;
        readonly Dictionary<string, string> groupKeyText = new Dictionary<string, string>(StringComparer.Ordinal);
        // The groups' places being sorted: a loop over a group in the key would be one at each comparison (and was)
        bool groupSorting, groupRefused;

        static bool IsGroup(ITypeSymbol type) =>
            type is INamedTypeSymbol named && named.Name == "IGrouping" && named.ContainingNamespace?.ToDisplayString() == "System.Linq";

        // Whether a call is a chain over a group (a lambda's parameter, a range variable or a loop's variable that is
        // one): a loop inside the groups' loop.
        bool OverGroup(InvocationExpressionSyntax call) =>
            ChainOf(call, model) is LinqChain chain && chain.Source != null && IsGroup(model.GetTypeInfo(chain.Source).Type);

        // Whether a lambda's body (a clause's) has a chain over a group in it, whose own lambdas are its loop's: each is
        // weighed as any lambda's is, with what is in it.
        bool GroupsIn(SyntaxNode body) => body.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(OverGroup);

        // `g.Key`: the keys' list at the group's place. Null where `m` is no group's key.
        string GroupKey(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (symbol.Name != "Key" || !IsGroup(symbol.ContainingType))
                return null;
            // `....First().Key` of a chain over the groups: the chain gives the key (`KeyRead`)
            if (Strip(m.Expression) is InvocationExpressionSyntax)
                return Expression(m.Expression);
            string rows = Expression(m.Expression);
            if (groupKeyText.TryGetValue(rows, out var key))
                return key;
            return RefuseAt(m, "PCS0550", $"`{Short(m)}` can't be read here. Read a group's key inside `foreach (var g in items.GroupBy(...))` or in a step after the GroupBy.");
        }

        // ---- Whether a GroupBy is one the simulation writes ----

        // The group a GroupBy gives: `IGrouping<TKey, TElement>`.
        INamedTypeSymbol GroupTypeOf(SyntaxNode step)
        {
            var method = (step is InvocationExpressionSyntax call ? model.GetSymbolInfo(call) : model.GetSymbolInfo(step)).Symbol as IMethodSymbol;
            return ElementOf(method?.ReturnType) as INamedTypeSymbol;
        }

        bool GroupValid(LinqChain head, SyntaxNode step, INamedTypeSymbol group)
        {
            if (head.Source != null && head.Made == null && code != null && FoundSource(head.Source, model, out _, out _) != null && !head.Steps.Any(s => Changes(StepName(s, model))))
            {
                RefuseAt(step, "PCS0550", $"{Shown(step)} can't group entities directly. Group their values (`.Select(e => e.team).GroupBy(t => t)`), or fill a `Dictionary<key, List<...>>` in a `foreach`.");
                return false;
            }
            if (step is GroupClauseSyntax clause)
            {
                if (!ClauseValid(step, clause.ByExpression) || !ClauseValid(step, clause.GroupExpression))
                    return false;
            }
            else
            {
                var call = (InvocationExpressionSyntax)step;
                var args = call.ArgumentList.Arguments;
                var comparer = args.FirstOrDefault(a => IsComparer(model.GetTypeInfo(a.Expression).Type));
                if (comparer != null)
                {
                    RefuseAt(comparer, "PCS0550", "`GroupBy` can't take a comparer in simulated code. Remove it. To ignore case, use `GroupBy(x => x.name.ToUpper())`.");
                    return false;
                }
                if (args.Count == 2 && Strip(args[1].Expression) is LambdaExpressionSyntax result && model.GetSymbolInfo(result).Symbol is IMethodSymbol two && two.Parameters.Length == 2
                    || args.Count > 2)
                {
                    RefuseAt(call, "PCS0550", "This form of `GroupBy` isn't supported in simulated code. Use a `Select` after it: `.GroupBy(x => x.team).Select(g => (g.Key, g.Count()))`.");
                    return false;
                }
                if (args.Count == 0)
                    return false;
                foreach (var argument in args)
                    if (!ChainLambda(call, Strip(argument.Expression) as LambdaExpressionSyntax))
                        return false;
            }
            // (...checked after the arguments: with a result's lambda, what it gives is no group)
            if (group == null || group.TypeArguments.Length != 2)
            {
                RefuseAt(step, "PCS0550", $"{Shown(step)} has an unknown group type. Check the type of its key.");
                return false;
            }
            var key = group.TypeArguments[0];
            return key.SpecialType == SpecialType.System_Boolean || SetElement(step, key, "GroupBy");
        }

        // Whether what the groups go on to suits the groups the simulation keeps: a group is its key and its rows' list
        // in the loop over them, and no value. Said where it doesn't. (`KeyRead`: a group taken for its key alone.)
        bool GroupEnd(LinqChain tail, bool listed)
        {
            int made = tail.Steps.FindIndex(step => Changes(StepName(step, model)));
            foreach (var step in made < 0 ? tail.Steps : tail.Steps.Take(made))
            {
                string name = StepName(step, model);
                if (name is "Where" or "Select" or "SelectMany" or "Take" or "Skip" or "TakeWhile" or "SkipWhile" or "Let" or "AsEnumerable" || IsOrder(name) || IsThen(name))
                    continue;
                RefuseAt(step, "PCS0550", $"{Shown(step)} can't use whole groups. Select what you need first: `.Select(g => (g.Key, g.Count()))`.");
                return false;
            }
            if (made >= 0)
                return true;
            string end = listed || tail.End == null ? (listed ? "ToList" : null) : Written(EndName(tail.End, model));
            if (end == null || end is "Count" or "LongCount" or "Any" or "All" or "Sum" or "Min" or "Max" or "Average")
                return true;
            if (end == "ToDictionary" && tail.End.ArgumentList.Arguments.Count == 2)
                return true;
            if (end is "First" or "FirstOrDefault" or "Last" or "LastOrDefault" or "ElementAt" or "ElementAtOrDefault" or "MinBy" or "MaxBy"
                && tail.End.Parent is MemberAccessExpressionSyntax up && up.Expression == tail.End && up.Name.Identifier.ValueText == "Key")
            {
                tail.KeyRead = true;
                return true;
            }
            RefuseAt(tail.End ?? (SyntaxNode)tail.Query ?? tail.Steps.LastOrDefault(), "PCS0550", end == "ToDictionary"
                ? "`ToDictionary` can't store whole groups. Use `.ToDictionary(g => g.Key, g => g.ToList())`."
                : $"`{end}` can't return whole groups. Select what you need first (`.Select(g => g.Key)`), or use `foreach (var g in items.GroupBy(...))`.");
            return false;
        }

        // ---- The groups made ----

        // The lines that make a chain's groups, then what `rest` writes of the chain after its GroupBy (a chain of its
        // own over the groups). Null where refused.
        List<string> GroupWrite(LinqChain chain, SyntaxNode at, bool listed, Func<LinqChain, List<string>> rest, ForEachStatementSyntax each = null)
        {
            int place = chain.Steps.FindIndex(s => StepName(s, model) == "GroupBy");
            var step = chain.Steps[place];
            var head = new LinqChain { Source = chain.Source, Query = chain.Query, Made = chain.Made, MadeElement = chain.MadeElement };
            head.GroupFrom(chain);
            head.Steps.AddRange(chain.Steps.Take(place));
            var group = GroupTypeOf(step);
            if (!GroupValid(head, step, group))
                return null;
            var tail = new LinqChain { Query = chain.Query, End = chain.End, GroupType = group };
            tail.Steps.AddRange(chain.Steps.Skip(place + 1));
            if (!GroupEnd(tail, listed))
                return null;
            var lines = new List<string>();
            // A sort before the GroupBy: the sorted list first, which the groups are made from in its order
            head = SortedFirst(head, step, lines, at);
            if (head == null)
                return null;
            ITypeSymbol keyType = group.TypeArguments[0], rowType = group.TypeArguments[1];
            bool flag = keyType.SpecialType == SpecialType.System_Boolean;
            string groupOf = ChainName("groupOf", step), keys = ChainName("groupKeys", step), rows = ChainName("groupRows", step);
            lines.Add("mut Map<" + (flag ? "int" : KeyName(keyType, step)) + ", int> " + groupOf + " = [];");
            lines.Add("mut List<" + TypeName(keyType, step) + "> " + keys + " = [];");
            var reads = GroupReads(tail, each);
            if (reads == null)
                lines.Add("mut List<List<" + TypeName(rowType, step) + ">> " + rows + " = [];");
            // The rows' loop, each named as the key's lambda names it
            ExpressionSyntax keyBody, valueBody = null;
            var named = new List<ISymbol>();
            if (step is GroupClauseSyntax clause)
            {
                keyBody = clause.ByExpression;
                valueBody = clause.GroupExpression;
                if (ClauseVariable(clause, model) is ISymbol variable)
                    named.Add(variable);
            }
            else
            {
                var args = ((InvocationExpressionSyntax)step).ArgumentList.Arguments;
                var keyLambda = (LambdaExpressionSyntax)Strip(args[0].Expression);
                keyBody = LambdaBody(keyLambda);
                named.Add(ParameterOf(keyLambda, model));
                if (args.Count == 2)
                {
                    var valueLambda = (LambdaExpressionSyntax)Strip(args[1].Expression);
                    valueBody = LambdaBody(valueLambda);
                    named.Add(ParameterOf(valueLambda, model));
                }
            }
            var loopLines = new List<string>();
            var element = ChainOpen(head, loopLines, named[0]?.Name, at);
            if (element == null)
                return null;
            var loop = opened;
            foreach (var symbol in named)
                if (symbol != null && !renamed.ContainsKey(symbol))
                    renamed[symbol] = element.Name;
            string key = ChainName("groupKey", step), slot = flag ? "(" + key + " ? 1 : 0)" : key;
            loopLines.Add("    var " + key + " = " + Expression(keyBody) + ";");
            string value = valueBody == null || Strip(valueBody) is IdentifierNameSyntax same && named.Contains(model.GetSymbolInfo(same).Symbol, SymbolEqualityComparer.Default)
                ? element.Value : Expression(valueBody);
            // What each row does at its group's place, and what a new group starts with
            List<string> added = new List<string>(), starts = new List<string>();
            string found = ChainName("groupPlace", step);
            if (reads == null)
            {
                starts.Add(rows + ".Add([]);");
                added.Add(rows + "[" + found + "].Add(" + value + ");");
            }
            else
                GroupKept(reads, step, rows, found, value, value == element.Value, lines, starts, added);
            if (added.Count == 0)
            {
                loopLines.Add("    if (!" + groupOf + ".Has(" + slot + "))");
                loopLines.Add("    {");
                loopLines.Add("        " + groupOf + "[" + slot + "] = " + keys + ".count;");
            }
            else
            {
                loopLines.Add("    mut var " + found + " = " + groupOf + ".Get(" + slot + ") ?? -1;");
                loopLines.Add("    if (" + found + " < 0)");
                loopLines.Add("    {");
                loopLines.Add("        " + found + " = " + keys + ".count;");
                loopLines.Add("        " + groupOf + "[" + slot + "] = " + found + ";");
            }
            loopLines.Add("        " + keys + ".Add(" + key + ");");
            foreach (var line in starts)
                loopLines.Add("        " + line);
            loopLines.Add("    }");
            foreach (var line in added)
                loopLines.Add("    " + line);
            loopLines.Add("}");
            loopLines = Finished(loopLines, loop, at);
            if (head.Steps.Count > 0 && StepName(head.Steps[0], model) is "Concat" or "Union")
                loopLines = Joined(head, loopLines, loop, at);
            lines.AddRange(loopLines);
            tail.GroupKeys = keys;
            tail.GroupRows = rows;
            // A sort of the groups: their places, sorted
            tail = GroupOrdered(tail, lines, at, listed);
            if (tail == null)
                return null;
            var more = rest(tail);
            if (more == null)
                return null;
            lines.AddRange(more);
            return lines;
        }

        // A chain sorted before its GroupBy: the sorted list (made by the steps up to the sort), and the chain from
        // it on over that list. Null where refused.
        LinqChain SortedFirst(LinqChain head, SyntaxNode step, List<string> lines, SyntaxNode at)
        {
            int order = head.Steps.FindIndex(s => IsOrder(StepName(s, model)));
            if (order < 0)
                return head;
            if (head.GroupRows != null && !head.Steps.Take(order).Any(s => Changes(StepName(s, model))))
            {
                RefuseAt(head.Steps[order], "PCS0550", $"{Shown(head.Steps[order])} can't sort groups that are grouped again. Add a `Select` before grouping again.");
                return null;
            }
            int split = order + 1;
            while (split < head.Steps.Count && IsThen(StepName(head.Steps[split], model)))
                split++;
            var sorted = new LinqChain { Source = head.Source, Query = head.Query, Made = head.Made, MadeElement = head.MadeElement };
            sorted.GroupFrom(head);
            sorted.Steps.AddRange(head.Steps.Take(split));
            string name = ChainName("sorted", step);
            bool was = quietList;
            quietList = true;
            var made = ChainLines(sorted, name, null, at, list: true);
            quietList = was;
            if (made == null)
                return null;
            Report(head.Steps[order], "PCS0916", $"{Shown(head.Steps[order])} before {Shown(step)} builds a sorted list each time. To order only the groups, sort after grouping: `.GroupBy(...).OrderBy(g => g.Key)`.");
            lines.AddRange(made);
            var rest = new LinqChain { Query = head.Query, Made = name, MadeElement = ElementAfter(sorted) };
            rest.Steps.AddRange(sorted.Steps.OfType<LetClauseSyntax>());
            rest.Steps.AddRange(head.Steps.Skip(split));
            return rest;
        }

        // The groups sorted (`OrderBy(g => g.Key)`, `orderby g.Count()`): a list of the places of the groups that pass
        // the steps before the sort, sorted by their keys as a sorted list is (equal keys keep their order), and the
        // chain from the sort on over that list. Read for its first, the sort is the best group's loop, with no list.
        // Null where refused.
        LinqChain GroupOrdered(LinqChain tail, List<string> lines, SyntaxNode at, bool listed)
        {
            int sort = tail.Steps.FindIndex(s => IsOrder(StepName(s, model)));
            if (sort < 0 || tail.Steps.Take(sort).Any(s => Changes(StepName(s, model))))
                return tail;
            string end = tail.End == null || listed ? null : Written(EndName(tail.End, model));
            if (end is "First" or "FirstOrDefault" or "Last" or "LastOrDefault" && !tail.Steps.Skip(sort + 1).Any(s => InTurn(StepName(s, model))))
                return tail;
            int split = sort + 1;
            while (split < tail.Steps.Count && IsThen(StepName(tail.Steps[split], model)))
                split++;
            var first = new LinqChain { Query = tail.Query };
            first.GroupFrom(tail);
            first.Steps.AddRange(tail.Steps.Take(sort));
            string order = ChainName("order", tail.Steps[sort]);
            lines.Add("mut List<int> " + order + " = [];");
            var loopLines = new List<string>();
            var element = ChainOpen(first, loopLines, null, at);
            if (element == null)
                return null;
            var loop = opened;
            loopLines.Add("    " + order + ".Add(" + loop.Name + ");");
            loopLines.Add("}");
            lines.AddRange(Finished(loopLines, loop, at));
            string a = ChainName("a", at), b = ChainName("b", at);
            var sorts = tail.Steps.Skip(sort).Take(split - sort).ToList();
            var comparison = new List<string> { order + ".Sort(" + a + ", " + b + ")", "{" };
            for (int k = 0; k < sorts.Count; k++)
            {
                var keyType = model.GetTypeInfo(StepBody(sorts[k])).Type;
                if (!StepValid(sorts[k]) || !SortKey(sorts[k], keyType))
                    return null;
                string left = GroupSide(tail, sorts[k], a), right = GroupSide(tail, sorts[k], b);
                if (left == null || right == null)
                    return null;
                string less = Precedes(left, right, keyType, down: StepName(sorts[k], model).EndsWith("Descending", StringComparison.Ordinal));
                comparison.Add(k == sorts.Count - 1 ? "    return " + less + ";" : "    if (" + left + " != " + right + ") return " + less + ";");
            }
            comparison.Add("}");
            lines.AddRange(comparison);
            var rest = new LinqChain { Query = tail.Query, End = tail.End, GroupType = tail.GroupType, GroupKeys = tail.GroupKeys, GroupRows = tail.GroupRows, GroupOrder = order, KeyRead = tail.KeyRead };
            rest.Steps.AddRange(tail.Steps.Take(sort).OfType<LetClauseSyntax>());
            rest.Steps.AddRange(tail.Steps.Skip(split));
            return rest;
        }

        // A sort's key of the group at place `side` in a comparison: its rows' list there, its key there. Null where
        // the key holds a loop over the group (said).
        string GroupSide(LinqChain tail, SyntaxNode sort, string side)
        {
            string rows = tail.GroupRows + "[" + side + "]";
            groupKeyText[rows] = tail.GroupKeys + "[" + side + "]";
            bool was = groupSorting;
            groupSorting = true;
            groupRefused = false;
            string key = SortSide(tail, sort, StepParameter(sort), rows);
            groupSorting = was;
            return groupRefused ? null : key;
        }

        // The groups' loop's first lines: a `for` over their places, or a `foreach` over the sorted list of them. A chain
        // over a group in the steps' lambdas from here on writes its loop into these lines.
        void GroupHeader(LinqChain chain, List<string> lines, string index, SyntaxNode body, OpenLoop loop)
        {
            loop.Name = index;
            loop.Bodied = body != null;
            loop.At = lines.Count;
            lines.Add(chain.GroupOrder != null
                ? "foreach (var " + index + " in " + chain.GroupOrder + ")"
                : "for (int " + index + " = 0; " + index + " < " + chain.GroupKeys + ".count; " + index + "++)");
            lines.Add("{");
            loop.End = lines.Count;
            groupLines = lines;
            groupMade = new HashSet<SyntaxNode>();
        }

        // ---- A chain over a group, in the steps' lambdas ----

        // A chain over a group in a lambda of the steps after a GroupBy: its loop inside the groups' loop, on the lines
        // before the step's (the end's) own; its result there. Null where the chain is no such one.
        string GroupCall(LinqChain chain, InvocationExpressionSyntax call)
        {
            if (chain.Source == null || !IsGroup(model.GetTypeInfo(chain.Source).Type))
                return null;
            var within = call.Ancestors().TakeWhile(a => a != aheadIn).ToList();
            if (!within.Any(a => a is AnonymousFunctionExpressionSyntax || a is QueryBodySyntax))
                return null;
            if (groupSorting && (groupRefused = true))
                return RefuseAt(call, "PCS0550", $"`{Short(call)}` can't be used as a sort key. Compute it first, then sort: `.Select(g => (g.Key, total: g.Sum(...))).OrderBy(t => t.total)`.");
            // In the lambdas of the groups' steps alone: a lambda of a row's inside one would be a loop for each row
            if (groupLines == null || within.OfType<AnonymousFunctionExpressionSyntax>().Any(f => !(model.GetSymbolInfo(f).Symbol is IMethodSymbol m && m.Parameters.Any(p => IsGroup(p.Type)))))
                return null;
            string into = ChainName(IntoName(EndName(chain.End, model)), call);
            if (groupMade.Contains(call))
                return into;
            var lines = ChainLines(chain, into, null, call);
            if (lines == null)
                return "default";
            groupMade.Add(call);
            foreach (var line in lines)
                groupLines.Add("    " + line);
            return into;
        }

        // ---- A `foreach` over the groups, and `AddRange` of what they give ----

        bool GroupForeach(CommonForEachStatementSyntax fe, LinqChain chain, int depth, string each, Action<int> first)
        {
            if (!chain.Steps.Any(step => StepName(step, model) == "GroupBy"))
                return false;
            var (saved, made) = (groupLines, groupMade);
            try
            {
                LinqChain tail = null;
                var lines = GroupWrite(chain, fe.Expression, false, rest => { tail = rest; return new List<string>(); }, fe as ForEachStatementSyntax);
                if (lines == null)
                    return true;
                foreach (var line in lines)
                    Line(depth, line);
                ChainForeach(fe, tail, depth, each, first);
            }
            finally
            {
                (groupLines, groupMade) = (saved, made);
            }
            return true;
        }

        // `list.AddRange(...GroupBy(...)...)`: the groups made, then their loop with the add, and no list between.
        bool GroupEach(LinqChain chain, string on, string verb, ExpressionSyntax other, int depth)
        {
            var (saved, made) = (groupLines, groupMade);
            try
            {
                var lines = GroupWrite(chain, other, false, tail =>
                {
                    var written = new List<string>();
                    if (tail.Steps.Any(step => IsOrder(StepName(step, model))))
                    {
                        // A sort after the groups' Select: its sorted list, then the add of each
                        string list = ChainName(verb == "Add" ? "added" : "removed", other), each = ChainName("item", other);
                        var sorted = ChainLines(tail, list, null, other, list: true);
                        if (sorted == null)
                            return null;
                        sorted.Add("foreach (var " + each + " in " + list + ") " + on + "." + verb + "(" + each + ");");
                        return sorted;
                    }
                    grows = on;
                    var element = ChainOpen(tail, written, null, other);
                    grows = null;
                    if (element == null)
                        return null;
                    var loop = opened;
                    written.Add("    " + on + "." + verb + "(" + element.Value + ");");
                    written.Add("}");
                    return Finished(written, loop, other);
                });
                foreach (var line in lines ?? new List<string>())
                    Line(depth, line);
            }
            finally
            {
                (groupLines, groupMade) = (saved, made);
            }
            return true;
        }

        // ---- Join ----

        // Whether `outer.Join(inner, o => o.key, i => i.key, (o, i) => ...)`, or a query's `join i in inner on o.key
        // equals i.key`, is one the simulation writes: said where not.
        bool JoinValid(LinqChain chain, SyntaxNode step)
        {
            ExpressionSyntax inner, outerKey;
            if (step is JoinClauseSyntax join)
            {
                if (join.Type != null)
                {
                    RefuseAt(join.Type, "PCS0550", $"Remove the type from this `join`: `join {join.Identifier} in ...`.");
                    return false;
                }
                if (!ClauseValid(step, join.LeftExpression) || !ClauseValid(step, join.RightExpression))
                    return false;
                inner = join.InExpression;
                outerKey = join.LeftExpression;
            }
            else
            {
                var call = (InvocationExpressionSyntax)step;
                var args = call.ArgumentList.Arguments;
                if (args.Count != 4)
                {
                    RefuseAt(args.Count > 4 ? args[4] : (SyntaxNode)call, "PCS0550", args.Count > 4
                        ? "`Join` can't take a comparer in simulated code. Remove it. Keys are compared by value."
                        : "`Join` needs four arguments: `outer.Join(inner, o => o.id, i => i.ownerId, (o, i) => ...)`.");
                    return false;
                }
                if (!ManyLambda(call, args[1].Expression, 1, "o => o.id") || !ManyLambda(call, args[2].Expression, 1, "i => i.ownerId") || !ManyLambda(call, args[3].Expression, 2, "(o, i) => ..."))
                    return false;
                inner = Strip(args[0].Expression);
                outerKey = LambdaBody((LambdaExpressionSyntax)Strip(args[1].Expression));
            }
            bool rows = FoundSource(inner, model, out _, out _) != null;
            if (rows || ChainOf(inner, model) != null && RangeOf(inner) == null)
            {
                RefuseAt(inner, "PCS0550", $"{Shown(step)} needs a list to join. Store it in a local first: `var others = {Short(inner)}.ToList();`");
                return false;
            }
            var keyType = model.GetTypeInfo(outerKey).Type;
            if (!(keyType?.SpecialType == SpecialType.System_Boolean || SetElement(step, keyType, "Join")))
                return false;
            return ChainSource(inner, model.GetTypeInfo(inner).Type) && QuietPart(inner) && SortAfterNest(chain, step);
        }

        // The Join's lines: the inner rows put in their key's list before the loop, and in the loop, the loop over the
        // list of the row's key, inside it (`Finished` closes it where the chain's loop closes).
        Element JoinLoop(LinqChain chain, List<SyntaxNode> steps, int i, Element outer, List<string> lines, OpenLoop loop, string wanted)
        {
            var step = steps[i];
            ExpressionSyntax inner, outerKey, innerKey;
            ISymbol innerNamed, outerNamed = null;
            LambdaExpressionSyntax result = null;
            if (step is JoinClauseSyntax join)
            {
                inner = join.InExpression;
                outerKey = join.LeftExpression;
                innerKey = join.RightExpression;
                innerNamed = model.GetDeclaredSymbol(join);
            }
            else
            {
                var args = ((InvocationExpressionSyntax)step).ArgumentList.Arguments;
                inner = Strip(args[0].Expression);
                var outerLambda = (LambdaExpressionSyntax)Strip(args[1].Expression);
                var innerLambda = (LambdaExpressionSyntax)Strip(args[2].Expression);
                result = (LambdaExpressionSyntax)Strip(args[3].Expression);
                outerKey = LambdaBody(outerLambda);
                innerKey = LambdaBody(innerLambda);
                outerNamed = ParameterOf(outerLambda, model);
                innerNamed = ParameterOf(innerLambda, model);
                var pair = ((IMethodSymbol)model.GetSymbolInfo(result).Symbol).Parameters;
                renamed[pair[0]] = outer.Name;
                if (outerNamed != null)
                    renamed[outerNamed] = outer.Name;
                innerNamed = innerNamed ?? pair[1];
            }
            var keyType = model.GetTypeInfo(outerKey).Type;
            var rowType = ElementOf(model.GetTypeInfo(inner).Type) ?? (model.GetTypeInfo(inner).Type?.SpecialType == SpecialType.System_String ? model.Compilation.GetSpecialType(SpecialType.System_Char) : null);
            bool flag = keyType.SpecialType == SpecialType.System_Boolean;
            string joinOf = ChainName("joinOf", step), joinRows = ChainName("joinRows", step);
            string each = ChainName(step is JoinClauseSyntax named ? named.Identifier.ValueText : innerNamed?.Name ?? "other", inner, own: true);
            string innerSlot = ChainName("joinKey", step), slot = flag ? "(" + innerSlot + " ? 1 : 0)" : innerSlot;
            renamed[innerNamed] = each;
            if (step is InvocationExpressionSyntax)
                renamed[((IMethodSymbol)model.GetSymbolInfo(result).Symbol).Parameters[1]] = each;
            // The inner rows, each in its key's list, in the order they come
            Before(loop, lines, "mut Map<" + (flag ? "int" : KeyName(keyType, step)) + ", int> " + joinOf + " = [];");
            Before(loop, lines, "mut List<List<" + TypeName(rowType, step) + ">> " + joinRows + " = [];");
            var header = new List<string>();
            ChainHeader(new LinqChain { Source = inner }, inner, header, RangeOf(inner) != null ? null : Expression(inner), each, false, null, new OpenLoop());
            foreach (var line in header)
                Before(loop, lines, line);
            Before(loop, lines, "    var " + innerSlot + " = " + Expression(innerKey) + ";");
            string found = ChainName("joinPlace", step);
            Before(loop, lines, "    mut var " + found + " = " + joinOf + ".Get(" + slot + ") ?? -1;");
            Before(loop, lines, "    if (" + found + " < 0)");
            Before(loop, lines, "    {");
            Before(loop, lines, "        " + found + " = " + joinRows + ".count;");
            Before(loop, lines, "        " + joinOf + "[" + slot + "] = " + found + ";");
            Before(loop, lines, "        " + joinRows + ".Add([]);");
            Before(loop, lines, "    }");
            Before(loop, lines, "    " + joinRows + "[" + found + "].Add(" + each + ");");
            Before(loop, lines, "}");
            // In the loop: the inner rows of the row's key
            string outerSlot = ChainName("joinedKey", step), sought = flag ? "(" + outerSlot + " ? 1 : 0)" : outerSlot;
            lines.Add("    var " + outerSlot + " = " + Expression(outerKey) + ";");
            string matched = ChainName("joinedPlace", step);
            lines.Add("    var " + matched + " = " + joinOf + ".Get(" + sought + ") ?? -1;");
            lines.Add("    if (" + matched + " < 0) continue;");
            lines.Add("    foreach (var " + each + " in " + joinRows + "[" + matched + "])");
            lines.Add("    {");
            lines.Add(NestMark + ChainName("ended", step));
            if (result == null)
                return outer;
            string value = Expression(LambdaBody(result));
            string selected = NextElement(chain, steps, i, wanted, LastName(LambdaBody(result)) ?? "pair");
            lines.Add("    var " + selected + " = " + value + ";");
            return new Element { Name = selected };
        }
    }
}
