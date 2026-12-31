// A chain's steps as calls and as a query's clauses, and a query itself. A step is a call (`Where(x => ...)`) or a
// clause of a query (`where ...`, an `orderby`'s each key, `select ...`, `let y = ...`): each has a name (LINQ's,
// which the query's clause is C#'s own words for), what it works out (the lambda's body, the clause's expression) and
// the element it names (the lambda's parameter, the query's range variable). A query is read into a chain as its
// calls are, from its `from` on, so `from e in enemies where e.hp > 0 orderby e.reach select e.name` is the same loop
// as `enemies.Where(e => e.hp > 0).OrderBy(e => e.reach).Select(e => e.name)`; `let y = f(e)` is a local of the loop,
// `var y = f(e);`, which the clauses after it name.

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
        // ---- A step: a call or a clause ----

        // What a step is, by LINQ's name for it: a call's method, a clause's call (`where` is `Where`, an `orderby`'s
        // first key `OrderBy` and the next `ThenBy`, a second `from` `SelectMany`), `Let` for a `let`.
        static string ClauseName(SyntaxNode clause)
        {
            switch (clause)
            {
                case WhereClauseSyntax _: return "Where";
                case SelectClauseSyntax _: return "Select";
                case LetClauseSyntax _: return "Let";
                case OrderingSyntax ordering:
                {
                    bool first = ordering.Parent is OrderByClauseSyntax order && order.Orderings.IndexOf(ordering) == 0;
                    bool down = ordering.AscendingOrDescendingKeyword.IsKind(SyntaxKind.DescendingKeyword);
                    return (first ? "OrderBy" : "ThenBy") + (down ? "Descending" : "");
                }
                // A `from` with a type is `Cast`; a second `from` is `SelectMany`
                case FromClauseSyntax from: return from.Parent is QueryExpressionSyntax ? "Cast" : "SelectMany";
                case JoinClauseSyntax join: return join.Into == null ? "Join" : "GroupJoin";
                case GroupClauseSyntax _: return "GroupBy";
            }
            return "";
        }

        // The words a query writes a step with, where it is a clause: `where`, `orderby`, `let`, `join`, ...
        static string ClauseWord(SyntaxNode clause)
        {
            switch (clause)
            {
                case WhereClauseSyntax _: return "where";
                case SelectClauseSyntax _: return "select";
                case LetClauseSyntax _: return "let";
                case OrderingSyntax _: return "orderby";
                case FromClauseSyntax from: return from.Parent is QueryExpressionSyntax ? "from " + from.Type : "from";
                case JoinClauseSyntax join: return join.Into == null ? "join" : "join ... into";
                case GroupClauseSyntax _: return "group ... by";
            }
            return null;
        }

        // A step's name as the code wrote it, for a message: `Join`, or `join` (a query's `Join`).
        string Shown(SyntaxNode step) =>
            step is InvocationExpressionSyntax ? $"`{StepName(step, model)}`" : $"`{ClauseWord(step)}` (a query's `{StepName(step, model)}`)";

        // The lambda a call step is given (its key's, beside a comparer of text): null for a clause.
        LambdaExpressionSyntax StepLambda(SyntaxNode step) => step is InvocationExpressionSyntax call ? SortLambda(call) : null;

        // What a step works out for each element: its lambda's body, or its clause's expression.
        ExpressionSyntax StepBody(SyntaxNode step)
        {
            switch (step)
            {
                case InvocationExpressionSyntax call: return SortLambda(call) is LambdaExpressionSyntax lambda ? LambdaBody(lambda) : null;
                case WhereClauseSyntax where: return where.Condition;
                case SelectClauseSyntax select: return select.Expression;
                case LetClauseSyntax let: return let.Expression;
                case OrderingSyntax ordering: return ordering.Expression;
            }
            return null;
        }

        // What a step names the element by: its lambda's parameter, or the query's range variable its clause stands
        // after (the `from`'s, or an `into`'s).
        ISymbol StepParameter(SyntaxNode step) =>
            step is InvocationExpressionSyntax call ? ParameterOf(SortLambda(call), model) : ClauseVariable(step, model);

        static ISymbol ClauseVariable(SyntaxNode clause, CachedModel m)
        {
            foreach (var up in clause.AncestorsAndSelf())
            {
                if (up is QueryBodySyntax body)
                    return body.Parent is QueryExpressionSyntax query ? m.GetDeclaredSymbol(query.FromClause)
                        : body.Parent is QueryContinuationSyntax into ? m.GetDeclaredSymbol(into) : null;
                if (up is FromClauseSyntax from && from.Parent is QueryExpressionSyntax)
                    return m.GetDeclaredSymbol(from);
            }
            return null;
        }

        // Whether a step's lambda or clause is one the loop can be written with: said where it isn't.
        bool StepValid(SyntaxNode step)
        {
            if (step is InvocationExpressionSyntax call)
                return ChainLambda(call, SortLambda(call));
            return ClauseAllowed(step, StepBody(step));
        }

        // The element a step gives (`null`: the one before it), where it gives another: a Select's value, a call's
        // sequence's element.
        ITypeSymbol StepElement(SyntaxNode step)
        {
            if (step is InvocationExpressionSyntax call)
                return StepName(call, model) == "AsEnumerable" ? null : ElementOf(model.GetTypeInfo(call).Type);
            return step is SelectClauseSyntax select ? model.GetTypeInfo(select.Expression).Type : null;
        }

        // What a chain's steps give, as the simulation's type: the source's elements (a text's chars), and what each
        // Select after it gives.
        ITypeSymbol ElementAfter(LinqChain chain)
        {
            ITypeSymbol element;
            if (chain.Made != null)
                element = chain.MadeElement;
            else if (chain.GroupType != null)
                element = chain.GroupType;
            else
            {
                var type = model.GetTypeInfo(chain.Source).Type;
                element = type?.SpecialType == SpecialType.System_String ? model.Compilation.GetSpecialType(SpecialType.System_Char) : ElementOf(type);
            }
            foreach (var step in chain.Steps)
                if (StepElement(step) is ITypeSymbol given)
                    element = given;
            return element;
        }

        // Whether `symbol` is named in any of `within`.
        bool Names(ISymbol symbol, IEnumerable<SyntaxNode> within) =>
            symbol != null && within.Where(node => node != null).SelectMany(node => node.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
                .Any(id => SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(id).Symbol, symbol));

        // `let y = f(x)`: `var y = f(x);` in the loop, which the clauses after it name.
        void LetLine(LetClauseSyntax let, List<string> lines)
        {
            string named = ChainName(let.Identifier.ValueText, let, own: true);
            lines.Add("    var " + named + " = " + Expression(let.Expression) + ";");
            renamed[model.GetDeclaredSymbol(let)] = named;
        }

        // ---- A sort, then more steps: the sorted list, then a loop over it ----

        // A sorted list's comparison names its two elements (`a`, `b`): a sort's key of one of them, where what a
        // `let` before the sort names is its expression again, of that element (the list holds the elements alone).
        string SortSide(LinqChain chain, SyntaxNode sort, ISymbol keyed, string side)
        {
            var saved = new List<(ISymbol Symbol, string Was)>();
            void name(ISymbol symbol, string text)
            {
                saved.Add((symbol, renamed.TryGetValue(symbol, out var was) ? was : null));
                renamed[symbol] = text;
            }
            name(keyed, side);
            foreach (var let in chain.Steps.TakeWhile(step => step != sort).OfType<LetClauseSyntax>())
                name(model.GetDeclaredSymbol(let), "(" + Expression(let.Expression) + ")");
            string key = Keyed(sort, Expression(StepBody(sort)));
            for (int i = saved.Count - 1; i >= 0; i--)
            {
                if (saved[i].Was == null)
                    renamed.Remove(saved[i].Symbol);
                else
                    renamed[saved[i].Symbol] = saved[i].Was;
            }
            return key;
        }

        // The lines that sort `list` as C#'s OrderBy sorts: equal keys keep their order, and ThenBy's keys order them first.
        // `side` is a sort's key of the element it is told the name of. A key that does something is worked out once for
        // each element, in their order, and kept beside them, as .NET does; any other is read where two are compared, which
        // comes out the same and keeps nothing. False where a key is refused.
        bool SortLines(List<string> lines, string list, string elementType, List<SyntaxNode> sorts, Func<SyntaxNode, string, string> side, SyntaxNode at)
        {
            var types = sorts.Select(sort => model.GetTypeInfo(StepBody(sort)).Type).ToList();
            for (int k = 0; k < sorts.Count; k++)
                if (!SortKey(sorts[k], types[k]))
                    return false;
            bool kept = sorts.Any(sort => !ChainQuiet(StepBody(sort), lambdas: true));
            string places = list;
            var keys = new List<string>();
            if (kept)
            {
                string each = ChainName(StepParameter(sorts[0])?.Name ?? "one", at), i = ChainName("i", at);
                for (int k = 0; k < sorts.Count; k++)
                {
                    keys.Add(ChainName(list + "Keys", sorts[k]));
                    lines.Add("mut List<" + TypeName(types[k], at) + "> " + keys[k] + " = [];");
                    lines.Add("foreach (var " + each + " in " + list + ") " + keys[k] + ".Add(" + side(sorts[k], each) + ");");
                }
                places = ChainName(list + "Places", at);
                lines.Add("mut List<int> " + places + " = [];");
                lines.Add("for (int " + i + " = 0; " + i + " < " + list + ".count; " + i + "++) " + places + ".Add(" + i + ");");
            }
            string a = ChainName("a", at), b = ChainName("b", at);
            lines.Add(places + ".Sort(" + a + ", " + b + ")");
            lines.Add("{");
            for (int k = 0; k < sorts.Count; k++)
            {
                string left = kept ? keys[k] + "[" + a + "]" : side(sorts[k], a), right = kept ? keys[k] + "[" + b + "]" : side(sorts[k], b);
                string less = Precedes(left, right, types[k], down: StepName(sorts[k], model).EndsWith("Descending", StringComparison.Ordinal));
                lines.Add(k == sorts.Count - 1 ? "    return " + less + ";" : "    if (" + left + " != " + right + ") return " + less + ";");
            }
            lines.Add("}");
            if (kept)
            {
                string inOrder = ChainName(list + "InOrder", at), place = ChainName("place", at);
                lines.Add("mut List<" + elementType + "> " + inOrder + " = [];");
                lines.Add("foreach (var " + place + " in " + places + ") " + inOrder + ".Add(" + list + "[" + place + "]);");
                lines.Add(list + " = " + inOrder + ";");
            }
            return true;
        }

        // Where steps a loop takes in the order the rows come follow a sort, the chain is two: what comes up to the sort
        // (and its ThenBys), made into a sorted list, and the rest over that list, a loop of its own. So for a list made
        // or gone through (`orderby ... select ...`, `.OrderBy(...).Select(...).ToList()`), for `Take`, `Skip`,
        // `TakeWhile` and `SkipWhile` after a sort, which read the sorted order whatever the end, and for the ends that
        // read it (`ElementAt`, `Aggregate`), with no steps between. (Default where it
        // isn't: a sort read for its first is one loop, Lowerer.Linq.cs.) A `let` before the sort is worked out
        // again in the second loop, where what follows names it. A query's rows stay as they were: a sorted list of
        // them is of their entities, which the steps after it would read through the World.
        bool quietList;

        (LinqChain Head, LinqChain Tail) Staged(LinqChain chain, bool listed, string end = null)
        {
            if (chain.Made != null || chain.Source != null && code != null && FoundSource(chain.Source, model, out _, out _) != null)
                return default;
            // (The groups a GroupBy made are sorted by their places: Lowerer.Linq.Group.cs)
            if (chain.GroupType != null && !chain.Steps.TakeWhile(step => !IsOrder(StepName(step, model))).Any(step => Changes(StepName(step, model))))
                return default;
            int order = chain.Steps.FindIndex(step => IsOrder(StepName(step, model)));
            if (order < 0 || chain.Steps.Count(step => IsOrder(StepName(step, model))) > 1)
                return default;
            int split = order + 1;
            while (split < chain.Steps.Count && IsThen(StepName(chain.Steps[split], model)))
                split++;
            var rest = chain.Steps.Skip(split).ToList();
            bool placed = end != null && EndInTurn(end);
            if (rest.Count == 0 ? !placed : !rest.All(step => StepName(step, model) is "Where" or "Select" or "Let" or "Take" or "Skip" or "TakeWhile" or "SkipWhile" or "Distinct"
                    or "SelectMany" or "Zip" or "Chunk" or "Append" or "Prepend" or "DefaultIfEmpty" or "Except" or "Intersect" or "Cast" or "OfType"))
                return default;
            if (!listed && !placed && !rest.Any(step => InTurn(StepName(step, model))))
                return default;
            return Parted(chain, split);
        }

        // A chain's first `split` steps, and the rest over the list those are made into
        (LinqChain Head, LinqChain Tail) Parted(LinqChain chain, int split)
        {
            var head = new LinqChain { Source = chain.Source, Query = chain.Query };
            head.GroupFrom(chain);
            head.Steps.AddRange(chain.Steps.Take(split));
            var tail = new LinqChain { Query = chain.Query, End = chain.End, MadeElement = ElementAfter(head) };
            tail.Steps.AddRange(head.Steps.OfType<LetClauseSyntax>());
            tail.Steps.AddRange(chain.Steps.Skip(split));
            return (head, tail);
        }

        // ---- `MinBy` and `MaxBy` ----

        // Whether `MinBy(f)` or `MaxBy(f)` is one the simulation writes as the best row by `f`: said where it isn't.
        // Of equal keys it is the first, as .NET's (which keeps the first whose key nothing after is under).
        bool ByValid(InvocationExpressionSyntax end, string name, SyntaxNode order)
        {
            if (order != null)
            {
                RefuseAt(order, "PCS0550", $"`{name}` can't follow `{StepName(order, model)}`. Sort by both keys: `.{(name == "MinBy" ? "OrderBy" : "OrderByDescending")}(x => x.hp).ThenBy(x => x.id).First()`.");
                return false;
            }
            var lambda = SortLambda(end);
            if (!ChainLambda(end, lambda))
                return false;
            return SortKey(end, model.GetTypeInfo(LambdaBody(lambda)).Type);
        }

        // ---- A query read as its calls ----

        // A query's clauses, in the order C# runs them, as the chain's first steps, and its `from`'s collection as the
        // chain's source: what that collection is a chain of (`from e in enemies.Where(...)`) stands before them.
        static void QueryInto(LinqChain chain, QueryExpressionSyntax query, CachedModel m)
        {
            var clauses = new List<SyntaxNode>();
            var from = query.FromClause;
            if (from.Type != null)
                clauses.Add(from);
            for (var body = query.Body; body != null; body = body.Continuation?.Body)
            {
                foreach (var clause in body.Clauses)
                {
                    if (clause is OrderByClauseSyntax order)
                        clauses.AddRange(order.Orderings);
                    else
                        clauses.Add(clause);
                }
                // `select x` of the range variable itself gives what came: no step (C# writes none, but for a query of
                // nothing else). A `select` before `into` names what it gives by the `into`'s name
                if (body.SelectOrGroup is SelectClauseSyntax select && Strip(select.Expression) is IdentifierNameSyntax same
                    && m.GetSymbolInfo(same).Symbol is IRangeVariableSymbol named && SymbolEqualityComparer.Default.Equals(named, ClauseVariable(select, m))
                    && !body.Clauses.Any(c => c is FromClauseSyntax || c is JoinClauseSyntax))
                    continue;
                clauses.Add(body.SelectOrGroup);
            }
            chain.Query = chain.Query ?? query;
            chain.Steps.InsertRange(0, clauses);
            var source = Strip(from.Expression);
            // `from x in xs.Where(...)`, `from x in (from y in ys ... select y)`: the chain goes on from that one's source
            var under = source is QueryExpressionSyntax || source is InvocationExpressionSyntax ? ChainOf(source, m) : null;
            if (under != null && under.End == null && under.Source != null)
            {
                chain.Steps.InsertRange(0, under.Steps);
                chain.Source = under.Source;
                chain.Query = under.Query ?? chain.Query;
                return;
            }
            chain.Source = source;
        }

        // Where a query reached no chain (a local of it, an argument): what to write. A query of what the simulation
        // writes no loop for says that step first.
        string QueryAlone(QueryExpressionSyntax query)
        {
            var chain = ChainOf(query, model);
            var unwritten = chain?.Steps.FirstOrDefault(step => !(StepName(step, model) is "Where" or "Select" or "AsEnumerable") && !IsOrder(StepName(step, model))
                && !WrittenSteps.Contains(StepName(step, model)));
            if (unwritten != null)
                return NoLoopFor(unwritten);
            return QueryUnread(query);
        }

        // A query that isn't read where it is written: kept in a local, handed on, or dropped. What to write, with the loop
        // that reads the local where there is one
        string QueryUnread(ExpressionSyntax query)
        {
            string text = Short(query), quoted = query is QueryExpressionSyntax ? "Simulated code can't keep a query" : $"`{text}` is a query, which simulated code can't keep";
            bool whole = !text.EndsWith("...", StringComparison.Ordinal);
            var at = query;
            while (at.Parent is ParenthesizedExpressionSyntax around)
                at = around;
            if (at.Parent is ExpressionStatementSyntax)
                return $"The result of `{text}` is never used. Add `.ToList()`, `.Count()`, `.Any()` or `.FirstOrDefault()`, or loop over it with `foreach`.";
            if (at.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax kept })
            {
                string name = kept.Identifier.ValueText;
                var loop = kept.FirstAncestorOrSelf<MemberDeclarationSyntax>()?.DescendantNodes().OfType<ForEachStatementSyntax>()
                    .FirstOrDefault(f => Strip(f.Expression) is IdentifierNameSyntax id && id.Identifier.ValueText == name);
                return $"{quoted} in `{name}`. Keep its items instead with `.ToList()`, or write it in the loop that reads it: "
                    + $"`foreach (var {loop?.Identifier.ValueText ?? "item"} in {(whole ? text : "...")})`.";
            }
            return $"{quoted} or hand on. Give its items instead: add `.ToList()`.";
        }

        // What a step the simulation writes no loop for is refused with.
        string NoLoopFor(SyntaxNode step) =>
            $"{Shown(step)} isn't supported in simulated code. {StepAdvice(StepName(step, model))}";
    }
}
