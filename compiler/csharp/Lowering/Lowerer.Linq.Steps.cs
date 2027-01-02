// LINQ's steps beyond Where, Select and a sort, and its ends beyond a count, a search, a total and a list
// (Lowerer.Linq.cs writes the loop): Take, Skip, TakeWhile, SkipWhile, Distinct, Reverse, ThenBy, ThenByDescending
// and Concat; Average, LongCount, Single, SingleOrDefault, ElementAt, ElementAtOrDefault, ToDictionary, ToHashSet and
// Aggregate; and a chain over a Queue, a Stack and `Enumerable.Range`. Each is a line or two of the chain's one loop,
// as a person writes it: a count that ends the loop, a set of what it has met, a `for` from the end, the loop
// written a second time over a second source. A query is read as its calls (Lowerer.Linq.Query.cs).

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
        // A chain's loop as ChainOpen opened it: where its loop's lines start in what it wrote (what the steps keep
        // before the loop goes there), where its steps' lines start, the loop's variable, whether it is a `foreach`
        // with a body of the code's own, and the keys ThenBy breaks a sort's ties with, for the best row.
        sealed class OpenLoop
        {
            public int At, End;
            public LinqChain Of;
            public string Name;
            public bool Bodied;
            public bool Works;              // Whether a lambda of the chain calls something, which could change what the loop reads
            public SyntaxNode Started;      // A `Skip` first of all, which the loop starts past (ChainHeader)
            // A step's value the loop's lines after it are run for once more (Lowerer.Linq.Many.cs)
            public RunOnce Extra;
            public readonly List<(string Name, bool Down, ITypeSymbol Type, SyntaxNode Step)> Then =
                new List<(string, bool, ITypeSymbol, SyntaxNode)>();
        }

        // The loop ChainOpen opened last: its caller reads it as soon as ChainOpen returns
        OpenLoop opened;

        static bool IsThen(string step) => step == "ThenBy" || step == "ThenByDescending";

        static readonly HashSet<string> WrittenSteps = new HashSet<string>(StringComparer.Ordinal)
        {
            "Take", "Skip", "TakeWhile", "SkipWhile", "Distinct", "Reverse", "ThenBy", "ThenByDescending", "Concat",
            // A query's `let`: a local of the loop (Lowerer.Linq.Query.cs)
            "Let",
            // Lowerer.Linq.Many.cs, Lowerer.Linq.Group.cs
            "SelectMany", "Zip", "Chunk", "Append", "Prepend", "DefaultIfEmpty", "Union", "Except", "Intersect", "Cast", "OfType", "GroupBy", "Join",
        };

        // A step that takes the rows in the order they come: after a sort, that order is in a sorted list alone
        static bool InTurn(string step) => step is "Take" or "Skip" or "TakeWhile" or "SkipWhile" or "Reverse" or "Concat" or "Zip" or "Chunk" or "Append" or "Prepend"
            or "DefaultIfEmpty";

        // Whether a step is given a lambda of the element (Take's argument is a count, Concat's a second source)
        // (and the steps of Lowerer.Linq.Many.cs and Lowerer.Linq.Group.cs, which weigh theirs themselves)
        static bool TakesLambda(string step) => !(step is "Take" or "Skip" or "Distinct" or "Reverse" or "Concat" or "Union" or "SelectMany" or "Zip" or "Chunk" or "Append"
            or "Prepend" or "DefaultIfEmpty" or "Except" or "Intersect" or "Cast" or "OfType" or "GroupBy" or "Join");

        // `Single` is `First` with a check that there is no second, and `SingleOrDefault` is `FirstOrDefault` so: the
        // simulation finds the first (and throws nothing).
        static string Written(string end) => end == "Single" ? "First" : end == "SingleOrDefault" ? "FirstOrDefault" : end;

        // ---- Steps ----

        // Whether a step beyond Where, Select and a sort stands where the simulation writes it: said where it doesn't.
        bool MoreStep(LinqChain chain, SyntaxNode step, string name)
        {
            if (!WrittenSteps.Contains(name))
            {
                RefuseAt(step, "PCS0550", NoLoopFor(step));
                return false;
            }
            int place = chain.Steps.IndexOf(step);
            var sort = chain.Steps.Take(place).FirstOrDefault(s => IsOrder(StepName(s, model)));
            if (InTurn(name) && sort != null)
            {
                string sorted = StepName(sort, model);
                RefuseAt(step, "PCS0550", name == "Reverse"
                    ? $"`Reverse` can't follow `{sorted}`. Use `{(sorted == "OrderBy" ? "OrderByDescending" : "OrderBy")}` instead."
                    : $"`{name}` can't follow `{sorted}`. Move it before the sort, or store `.{sorted}(...).ToList()` and read it by index.");
                return false;
            }
            // (A clause is none of these: Lowerer.Linq.Query.cs)
            if (!(step is InvocationExpressionSyntax call))
                return true;
            var args = call.ArgumentList.Arguments;
            switch (name)
            {
                case "Take": case "Skip":
                {
                    var count = args.Count == 1 ? model.GetTypeInfo(args[0].Expression).Type : null;
                    if (count?.SpecialType != SpecialType.System_Int32)
                    {
                        RefuseAt(step, "PCS0550", $"`{name}` needs a whole number here: `{name}(3)`. For a range like `Take(2..5)`, use `Skip(2).Take(3)`.");
                        return false;
                    }
                    return true;
                }
                case "Distinct":
                {
                    if (args.Count > 0)
                    {
                        RefuseAt(args[0], "PCS0550", "`Distinct` can't take a comparer in simulated code. Remove it, or compare a field: `.Select(x => x.id).Distinct()`.");
                        return false;
                    }
                    // A query's rows are each another entity: none is met twice
                    if (chain.Source != null && FoundSource(chain.Source, model, out _, out _) != null && !chain.Steps.Take(place).Any(s => Changes(StepName(s, model))))
                        return true;
                    return SetElement(step, ElementOf(model.GetTypeInfo(step).Type), "Distinct");
                }
                case "Reverse":
                {
                    var other = chain.Steps.Take(place).FirstOrDefault(s => !(StepName(s, model) is "Where" or "Select" or "AsEnumerable"));
                    if (other != null || chain.Source == null && chain.Made == null)
                    {
                        RefuseAt(step, "PCS0550", $"`Reverse` can't follow `{(other == null ? "GroupBy" : StepName(other, model))}`. Move it to the start, or store the list with `.ToList()` and loop from its end.");
                        return false;
                    }
                    if (chain.Steps.Count(s => StepName(s, model) == "Reverse") > 1)
                    {
                        RefuseAt(step, "PCS0550", "The two `Reverse` steps cancel out. Remove both.");
                        return false;
                    }
                    var type = chain.Made != null ? null : model.GetTypeInfo(chain.Source).Type;
                    if (chain.Made == null && (!(IsCollection(type, "List") || type is IArrayTypeSymbol || IsQueue(type) || IsStack(type)) || FoundSource(chain.Source, model, out _, out _) != null))
                    {
                        RefuseAt(step, "PCS0550", $"`Reverse` needs a List, an array, a Queue or a Stack. Use `.ToList()` and loop from the end: `for (int i = list.Count - 1; i >= 0; i--)`.");
                        return false;
                    }
                    return true;
                }
                case "Concat": case "Union":
                {
                    if (name == "Union" && args.Count != 1)
                    {
                        RefuseAt(args.Count > 1 ? args[1] : (SyntaxNode)call, "PCS0550", "`Union` can't take a comparer in simulated code. Remove it, or compare a field: `.Select(x => x.id)` on both.");
                        return false;
                    }
                    if (name == "Union" && !SetElement(step, ElementOf(model.GetTypeInfo(step).Type), name))
                        return false;
                    // (`a.Concat(b).Concat(c)`: the loop once for each)
                    if (place != 0 && !(name == "Concat" && chain.Steps.Take(place).All(s => StepName(s, model) == "Concat")))
                    {
                        string after = StepName(chain.Steps.Take(place).FirstOrDefault(s => StepName(s, model) != "Concat") ?? chain.Steps[0], model);
                        RefuseAt(step, "PCS0550", $"`{name}` must come first in a query, not after `{after}`. Store the first part in a local with `.ToList()`, then call `{name}` on it.");
                        return false;
                    }
                    var second = Strip(args[0].Expression);
                    foreach (var source in new[] { chain.Source, second })
                    {
                        bool rows = FoundSource(source, model, out _, out _) != null;
                        bool view = source is MemberAccessExpressionSyntax part && model.GetSymbolInfo(part).Symbol is IPropertySymbol keys && IsCollection(keys.ContainingType, "Dictionary")
                            && keys.Name is "Keys" or "Values";
                        // (one made a list where it stands is a list: its loop goes before this one)
                        bool chained = source == second && ChainOf(source, model) is LinqChain { End: var end } && !(end != null && EndName(end, model) is "ToList" or "ToArray") && RangeOf(source) == null;
                        if (rows || view || chained)
                        {
                            RefuseAt(source, "PCS0550", $"`{name}` can't join `{Short(source)}` directly. Store it in a local first: `var others = {Short(source)}.ToList();`");
                            return false;
                        }
                    }
                    return ChainSource(second, model.GetTypeInfo(second).Type);
                }
            }
            return true;
        }

        // What a chain is handed beside its lambdas (its source, how many, a second source, what is sought), where any of it
        // calls something: worked out first and kept, in the order it is written, as C# works it out before the loop. Of
        // `[..a, Next()]` (`at`, or the chain's end) C# works out what comes up to its last spread, then adds it all, and the
        // rest one by one; and each in turn where it can't tell how many a spread has (Lowerer.ReadAs.Listed.cs).
        // `write` then writes the chain, which reads what is kept. (A `Prepend`'s value goes through the lambdas before the
        // loop over the source, which is worked out ahead of that too.)
        List<string> Handing(LinqChain chain, SyntaxNode at, Func<List<string>> write)
        {
            if ((chain.End ?? at as InvocationExpressionSyntax) is InvocationExpressionSyntax end && end.ArgumentList.OpenParenToken.TrailingTrivia.ToString() == ListedInTurn)
                return write();
            var handed = HandedTo(chain).ToList();
            if (handed.Count > 0 && handed[handed.Count - 1].GetTrailingTrivia().ToString() == ListedMark)
                handed.RemoveAt(handed.Count - 1);
            var kept = new List<ExpressionSyntax>();
            var lines = new List<string>();
            if (handed.Any(e => !Calm(e)) || chain.Steps.Any(step => StepName(step, model) == "Prepend"))
            {
                if (chain.Source != null && FoundSource(chain.Source, model, out _, out _) == null)
                    handed.Insert(0, chain.Source);
                if (Replaced(handed))
                    return null;
                foreach (var e in handed.SelectMany(Lazily).SelectMany(e => RangeOf(e) is InvocationExpressionSyntax range ? range.ArgumentList.Arguments.Select(a => Strip(a.Expression)) : new[] { e }))
                {
                    var type = model.GetTypeInfo(e).Type;
                    if (chainKept.ContainsKey(e) || model.GetConstantValue(e).HasValue || Calm(e) && (e == chain.Source || ElementOf(type) != null))
                        continue;
                    string name = ChainName(e == chain.Source ? "source" : "handed", e);
                    string value = Expression(e);
                    lines.Add((value.StartsWith("[", StringComparison.Ordinal) ? TypeName(type, e) : "var") + " " + name + " = " + value + ";");
                    kept.Add(e);
                    chainKept[e] = name;
                }
            }
            var written = write();
            foreach (var e in kept)
                chainKept.Remove(e);
            return written == null ? null : lines.Concat(written).ToList();
        }

        IEnumerable<ExpressionSyntax> HandedTo(LinqChain chain) => chain.Steps.OfType<InvocationExpressionSyntax>().Append(chain.End).Where(call => call != null)
            .SelectMany(call => call.ArgumentList.Arguments).Select(argument => Strip(argument.Expression)).Where(e => !(e is LambdaExpressionSyntax) && !SortComparer(e)
                && !(ChainOf(e, model) is LinqChain { End: null, Steps: { Count: > 0 } })); // (a query nothing ends is the step's to refuse)

        // Whether what is worked out after one of these lists gives its place another list, where the loop would read that: said
        // where it does.
        bool Replaced(List<ExpressionSyntax> handed)
        {
            for (int i = 0; i < handed.Count; i++)
                if (Calm(handed[i]) && IsPlace(handed[i]) && model.GetSymbolInfo(handed[i]).Symbol is ISymbol place
                    && handed.Skip(i + 1).FirstOrDefault(e => !Calm(e) && MayRead(e, (at, m) => at.Parent is AssignmentExpressionSyntax set && set.Left == at && Same(m.GetSymbolInfo(at).Symbol, place), model)) is ExpressionSyntax gives)
                {
                    RefuseAt(gives, "PCS0550", $"`{Short(gives)}` may change what `{Short(handed[i])}` reads. Store one of them in a local on the line before.");
                    return true;
                }
            return false;
        }

        // What of `e` is worked out where it's written: all of it, but of a query spread in a `[..]`, which runs when its items
        // are read, only what it's handed (Lowerer.ReadAs.Listed.cs).
        IEnumerable<ExpressionSyntax> Lazily(ExpressionSyntax e) => OfListed(e as InvocationExpressionSyntax) && ChainOf(e, model) is LinqChain query && query.Source != null
            ? HandedTo(query).Prepend(query.Source).SelectMany(Lazily) : new[] { e };

        // Whether one of a chain's lambdas (or clauses) calls something.
        bool Works(LinqChain chain) => chain.Steps.Append(chain.End).Any(Works);

        bool Works(SyntaxNode step) => step is InvocationExpressionSyntax call
            ? call.ArgumentList.Arguments.Any(argument => Strip(argument.Expression) is LambdaExpressionSyntax lambda && !Calm(lambda)) : step != null && !Calm(step);

        // A source the loop reads by its places: kept first, where it is worked out.
        string Once(string source, ExpressionSyntax from, List<string> lines, LinqChain chain, SyntaxNode body) =>
            Simple(source) || IsPlace(from) && Calm(from) && !SaysName(from) && !IndexMoves(from, chain.Steps.Append(chain.End).SelectMany(EachTime).Append(body)) ? source : KeptSource(SayCopies && IsPlace(from) ? Copied(source) : source, from, lines);

        // A source worked out once, before the loop: the local it is kept in.
        string KeptSource(string source, SyntaxNode at, List<string> lines)
        {
            string kept = ChainName("source", at);
            lines.Add("var " + kept + " = " + source + ";");
            return kept;
        }

        // Whether the simulation keeps `type` in a set (or as a dictionary's key): said where it doesn't.
        bool SetElement(SyntaxNode at, ITypeSymbol type, string name)
        {
            if (type != null && (type.TypeKind == TypeKind.Enum || type.SpecialType is SpecialType.System_Byte or SpecialType.System_Char or SpecialType.System_Int32
                    or SpecialType.System_Int64 or SpecialType.System_String || IsIdentity(type) || IsEntityObject(type) || IsPurr(type, "Entity") || IsPurr(type, "LocalEntity") || IsPurr(type, "PlayerID")))
                return true;
            string shown = type == null ? "an unknown type" : "`" + type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) + "`";
            string advice = type?.SpecialType == SpecialType.System_Single || type?.SpecialType == SpecialType.System_Double
                ? "Use a whole number instead: `.Select(x => (int)(x * 100))`"
                : type?.SpecialType == SpecialType.System_Boolean
                ? "Use `Any` to check for each value"
                : name == "ToDictionary"
                ? "Use a field as the key: `ToDictionary(x => x.id)`"
                : name is "GroupBy" or "Join"
                ? $"{(name == "Join" ? "Join" : "Group")} by one field, or combine fields into a number: `x.a * 1000 + x.b`"
                : "Select a field first: `.Select(x => x.id)`";
            RefuseAt(at, "PCS0550", $"`{name}` can't compare {shown} values in simulated code. {advice}.");
            return false;
        }

        // What a sequence's elements are.
        static ITypeSymbol ElementOf(ITypeSymbol type) =>
            type is IArrayTypeSymbol array ? array.ElementType
            : type?.SpecialType == SpecialType.System_String ? null
            : (type as INamedTypeSymbol)?.AllInterfaces.Concat(new[] { (INamedTypeSymbol)type }).FirstOrDefault(i => i.Name == "IEnumerable" && i.TypeArguments.Length == 1)?.TypeArguments[0];

        // A line a step keeps before the chain's loop (a count, a set of what it has met).
        static void Before(OpenLoop loop, List<string> lines, string line)
        {
            lines.Insert(loop.At, line);
            loop.At++;
            loop.End++;
        }

        // What a step is handed, as the loop reads it: a number as it is; anything else read once before the loop
        // where the loop's own body may change it (a `foreach` over the chain), or where it is worked out.
        string Kept(ExpressionSyntax e, string wanted, bool bodied, SyntaxNode at, Action<string> before)
        {
            string text = Expression(e);
            if (e is LiteralExpressionSyntax || Strip(e) is PrefixUnaryExpressionSyntax minus && minus.Operand is LiteralExpressionSyntax
                || !bodied && Simple(text) && !Grows(text))
                return text;
            string name = ChainName(wanted, at);
            // (a new array written there has no type of its own in Purr)
            before((text.StartsWith("[", StringComparison.Ordinal) ? TypeName(HandedType(Strip(e)) ?? model.GetTypeInfo(e).Type, at) : "var") + " " + name + " = " + text + ";");
            return name;
        }

        // A step's lines in the loop, where it is one of these: true where it was.
        bool MoreStepLines(SyntaxNode step, string name, Element element, List<string> lines, string key, OpenLoop loop)
        {
            switch (name)
            {
                case "Take":
                {
                    string limit = Kept(((InvocationExpressionSyntax)step).ArgumentList.Arguments[0].Expression, "limit", loop.Bodied || loop.Works, step, line => Before(loop, lines, line));
                    string taken = ChainName("taken", step), enough = "    if (" + taken + " >= " + limit + ") break;";
                    Before(loop, lines, "mut int " + taken + " = 0;");
                    // As .NET ends it: once it has them, before the steps ahead of it see another row (in each loop there is
                    // so far; and here, for a value run through once more: Lowerer.Linq.Many.cs)
                    if (lines.Contains(RunMark))
                        lines.Add(enough);
                    lines.Add("    " + taken + " += 1;");
                    for (int l = lines.Count - 1; l >= loop.End; l--)
                        if (lines[l].StartsWith(NestMark, StringComparison.Ordinal))
                            lines.Insert(l + 1, enough);
                    lines.Insert(loop.End, enough);
                    return true;
                }
                case "Skip" when loop.Started == step:
                    return true;
                case "Skip":
                {
                    string skip = Kept(((InvocationExpressionSyntax)step).ArgumentList.Arguments[0].Expression, "skip", loop.Bodied || loop.Works, step, line => Before(loop, lines, line));
                    string skipped = ChainName("skipped", step);
                    Before(loop, lines, "mut int " + skipped + " = 0;");
                    lines.Add("    if (" + skipped + " < " + skip + ")");
                    lines.Add("    {");
                    lines.Add("        " + skipped + " += 1;");
                    lines.Add("        continue;");
                    lines.Add("    }");
                    return true;
                }
                case "TakeWhile":
                    lines.Add("    if (" + Not(Expression(StepBody(step))) + ") break;");
                    return true;
                case "SkipWhile":
                {
                    string skipping = ChainName("skipping", step), test = Expression(StepBody(step));
                    Before(loop, lines, "mut bool " + skipping + " = true;");
                    lines.Add("    if (" + skipping + " && " + (Top(test) ? test : "(" + test + ")") + ") continue;");
                    lines.Add("    " + skipping + " = false;");
                    return true;
                }
                case "Distinct":
                {
                    // A query's rows are each another entity
                    if (element.Row)
                        return true;
                    string seen = ChainName("seen", step);
                    Before(loop, lines, "mut Set<" + KeyName(ElementOf(model.GetTypeInfo(step).Type), step) + "> " + seen + " = [];");
                    lines.Add("    if (!" + seen + ".Add(" + element.Value + ")) continue;");
                    return true;
                }
                // The loop's own header (ChainHeader), and the loop written again over the second source (ChainLines)
                case "Reverse": case "Concat":
                    return true;
                case "ThenBy": case "ThenByDescending":
                    // The sorted list's ties are the caller's comparison's; the best row keeps each key beside the first
                    if (key != null)
                    {
                        string then = ChainName("tie", step);
                        loop.Then.Add((then, name == "ThenByDescending", model.GetTypeInfo(StepBody(step)).Type, step));
                        lines.Add("    var " + then + " = " + Keyed(step, Expression(StepBody(step))) + ";");
                    }
                    return true;
            }
            return false;
        }

        // ---- The loop's header ----

        // `Enumerable.Range(start, count)`, where `e` is one.
        static InvocationExpressionSyntax RangeCall(ExpressionSyntax e, CachedModel m) =>
            Strip(e) is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count == 2 && m.GetSymbolInfo(call).Symbol is IMethodSymbol method
            && method.Name == "Range" && method.ReducedFrom == null && IsLinq(method) ? call : null;

        InvocationExpressionSyntax RangeOf(ExpressionSyntax e) => RangeCall(e, model);

        // The loop's first lines: `foreach (var item in source)` and `{`, or a `for` where the source is gone through
        // by place: a queue from its first element and a stack from its top, as .NET goes through them (and a
        // `foreach` over one here, Lowerer.Collections.cs), either the other way and a list from its end for
        // `Reverse`, and the whole numbers of `Enumerable.Range`. `plain`: a query's rows or a dictionary's entries,
        // gone through as they are.
        void ChainHeader(LinqChain chain, ExpressionSyntax from, List<string> lines, string source, string name, bool plain, SyntaxNode body, OpenLoop loop)
        {
            loop.Name = name;
            loop.Bodied = body != null;
            loop.Works = Works(chain);
            // (A list a step before made has no source of the code's: a `foreach` over it, Lowerer.Linq.Query.cs)
            var type = from == null ? null : model.GetTypeInfo(from).Type;
            // The list the loop adds to, by another name: as many as it had
            bool grows = !plain && grown != null && from != null && RangeOf(from) == null && MayBeOne(type, grown, from);
            bool reversed = chain.Backwards || chain.Steps.Any(s => StepName(s, model) == "Reverse");
            if (!plain && from != null && RangeOf(from) is InvocationExpressionSyntax range)
            {
                var args = range.ArgumentList.Arguments;
                string start = Kept(args[0].Expression, "start", loop.Bodied || loop.Works, from, lines.Add);
                string count = Kept(args[1].Expression, "count", loop.Bodied || loop.Works, from, lines.Add);
                loop.At = lines.Count;
                if (start == "0")
                {
                    lines.Add("for (int " + name + " = 0; " + name + " < " + count + "; " + name + "++)");
                    lines.Add("{");
                }
                else
                {
                    // Counted from 0, so that the last of the numbers is no sum past the largest int
                    string i = ChainName("i", from);
                    lines.Add("for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++)");
                    lines.Add("{");
                    lines.Add("    var " + name + " = " + start + " + " + i + ";");
                }
            }
            else if (!plain && (IsQueue(type) || IsStack(type) || reversed))
            {
                // C#'s `Reverse` takes the source as it is when the loop starts: where the loop may change it, the loop goes
                // through a copy
                if (reversed && from != null && body != null && ChangesSource(body, from))
                {
                    string copy = ChainName("reversed", from);
                    // (Another's list too, where a method or a choice gives it)
                    string taken = !SayCopies || MadeHere(from, model) ? source : IsPlace(Strip(from)) ? Copied(from) : Copied(source);
                    lines.Add("var " + copy + " = " + taken + ";");
                    source = copy;
                }
                else
                    source = Once(source, from, lines, chain, body);
                loop.At = lines.Count;
                string i = ChainName("purrAt", (SyntaxNode)from ?? chain.Steps[0]); // (no name of the code's: what is said of an element names the lambda's own)
                string items = IsQueue(type) || IsStack(type) ? source + ".items" : source;
                string low = IsQueue(type) ? source + ".head" : "0";
                bool up = IsQueue(type) ? !reversed : IsStack(type) && reversed;
                lines.Add(up
                    ? "for (int " + i + " = " + low + "; " + i + " < " + items + ".count; " + i + "++)"
                    : "for (int " + i + " = " + items + ".count - 1; " + i + " >= " + low + "; " + i + "--)");
                lines.Add("{");
                lines.Add("    var " + name + " = " + items + "[" + i + "];");
            }
            // `items.Skip(n)`: a list or an array from there on
            else if (!plain && from != null && chain.Steps.FirstOrDefault() is InvocationExpressionSyntax first && StepName(first, model) == "Skip" && (IsCollection(type, "List") || RankOf(type) == 1) && (body == null || !Mentions(body, from)))
            {
                var past = first.ArgumentList.Arguments[0].Expression;
                string skip = Kept(past, "skip", loop.Bodied || loop.Works, first, lines.Add), i = ChainName("purrAt", from);
                source = Once(source, from, lines, chain, body);
                string count = grows ? CountKept(source, from, lines) : source + ".count";
                loop.Started = first;
                loop.At = lines.Count;
                lines.Add("for (int " + i + " = " + (Strip(past) is LiteralExpressionSyntax ? skip : skip + " > 0 ? " + skip + " : 0") + "; " + i + " < " + count + "; " + i + "++)");
                lines.Add("{");
                lines.Add("    var " + name + " = " + source + "[" + i + "];");
            }
            else if (grows && IsCollection(type, "List"))
            {
                source = Once(source, from, lines, chain, body);
                string count = CountKept(source, from, lines), i = ChainName("purrAt", from);
                loop.At = lines.Count;
                lines.Add("for (int " + i + " = 0; " + i + " < " + count + "; " + i + "++)");
                lines.Add("{");
                lines.Add("    var " + name + " = " + source + "[" + i + "];");
            }
            else
            {
                if (grows && grownAnew)
                    source = KeptSource(Copied(source), from, lines);
                loop.At = lines.Count;
                lines.Add("foreach (var " + name + " in " + source + ")");
                lines.Add("{");
            }
            loop.End = lines.Count;
        }

        string CountKept(string source, SyntaxNode at, List<string> lines)
        {
            string count = ChainName("count", at);
            lines.Add("int " + count + " = " + source + ".count;");
            return count;
        }

        // Whether `body` names what the place `e` names.
        bool Mentions(SyntaxNode body, ExpressionSyntax e)
        {
            var symbol = model.GetSymbolInfo(Strip(e)).Symbol;
            return symbol != null && body.Under<IdentifierNameSyntax>().Any(id => Same(model.GetSymbolInfo(id).Symbol, symbol));
        }

        // ---- `Concat`: the loop written again, over each source after the first ----

        // The sources a chain that starts with `a.Concat(b).Concat(c)`, or `a.Union(b)`, joins to its first.
        List<ExpressionSyntax> JoinedTo(LinqChain chain) =>
            chain.Steps.TakeWhile((step, i) => StepName(step, model) is var name && (name == "Concat" || i == 0 && name == "Union"))
                .Select(step => Strip(((InvocationExpressionSyntax)step).ArgumentList.Arguments[0].Expression)).ToList();

        // The lines of a chain that starts with `a.Concat(b)`: what is kept before the loop, the loop over `a`, and
        // the same loop over `b`, and over each after it, which runs where none before it ended the chain (a `break`:
        // what was sought is found, or `Take` has taken all).
        List<string> Joined(LinqChain chain, List<string> lines, OpenLoop loop, SyntaxNode at)
        {
            var others = JoinedTo(chain);
            var concat = (InvocationExpressionSyntax)chain.Steps[0];
            var body = lines.Skip(loop.End).ToList();
            var joined = lines.Take(loop.At).ToList();
            int before = loop.At;
            string ended = body.Any(Breaks) ? ChainName("ended", concat) : null;
            // The body with what says it ended the chain, for every loop another comes after
            var told = body;
            if (ended != null)
            {
                joined.Add("mut bool " + ended + " = false;");
                Ended(body, ended, told = new List<string>());
            }
            // What is written out (`a.Concat(new[] { b, c })`) and only added is added, one by one, with no loop over it
            string add = body.Count == 2 && body[1] == "}" && body[0].EndsWith(".Add(" + loop.Name + ");", StringComparison.Ordinal) ? body[0].Substring(0, body[0].Length - loop.Name.Length - 2).Trim() : null;
            bool Added(ExpressionSyntax source)
            {
                if (add == null || chainKept.ContainsKey(source) || !(ArrayElements(source) is InitializerExpressionSyntax written) || RankOf(model.GetTypeInfo(source).Type) != 1)
                    return false;
                joined.AddRange(written.Expressions.Select(element => add + Expression(element) + ");"));
                return true;
            }
            if (chain.Source == null || loop.End - loop.At != 2 || !Added(chain.Source))
            {
                joined.AddRange(lines.Skip(loop.At).Take(loop.End - loop.At));
                joined.AddRange(told);
            }
            for (int i = 0; i < others.Count; i++)
            {
                var other = others[i];
                if (Added(other))
                    continue;
                var header = new List<string>();
                var again = new OpenLoop();
                string source = RangeOf(other) != null ? null : Expression(other);
                if (source != null && Grows(source))
                {
                    string kept = ChainName("others", other);
                    before++;
                    joined.Insert(0, "List<" + TypeName(ElementOf(model.GetTypeInfo(other).Type), other) + "> " + kept + " = " + Copied(source) + ";");
                    source = kept;
                }
                ChainHeader(new LinqChain { Source = other }, other, header, source, loop.Name, false, null, again);
                // (The list that's added to, by another name: as it was before the first is added)
                if (grown != null)
                {
                    joined.InsertRange(before, header.Take(again.At));
                    before += again.At;
                }
                else
                    joined.AddRange(header.Take(again.At));
                var loopAgain = header.Skip(again.At).Concat(i == others.Count - 1 ? body : told).ToList();
                if (ended == null)
                {
                    joined.AddRange(loopAgain);
                    continue;
                }
                joined.Add("if (!" + ended + ")");
                joined.Add("{");
                joined.AddRange(loopAgain.Select(line => "    " + line));
                joined.Add("}");
            }
            return joined;
        }

        // ---- Ends ----

        static bool MoreEnd(string end) => end is "ElementAt" or "ElementAtOrDefault" or "ToDictionary" or "ToHashSet" or "Aggregate";

        // An end whose order matters, and is the rows' as they come: after a sort, a sorted list's
        static bool EndInTurn(string end) => end is "ElementAt" or "ElementAtOrDefault" or "Aggregate" or "SequenceEqual";

        // Whether one of these ends is given what the simulation writes: said where it isn't.
        bool MoreEndValid(InvocationExpressionSyntax end, string name, ITypeSymbol result)
        {
            var args = end.ArgumentList.Arguments;
            switch (name)
            {
                case "ElementAt": case "ElementAtOrDefault":
                    if (args.Count != 1 || model.GetTypeInfo(args[0].Expression).Type?.SpecialType != SpecialType.System_Int32)
                    {
                        RefuseAt(end, "PCS0550", $"`{name}` needs an index from the start: `{name}(2)`. To count from the end, use `.ToList()` and `list[list.Count - 1]`.");
                        return false;
                    }
                    return true;
                case "ToHashSet":
                    if (args.Count > 0)
                    {
                        RefuseAt(args[0], "PCS0550", "`ToHashSet` can't take a comparer in simulated code. Remove it. Items are compared by value.");
                        return false;
                    }
                    return SetElement(end, ElementOf(result), name);
                case "ToDictionary":
                    if (args.Count > 2 || args.Any(a => !(Strip(a.Expression) is LambdaExpressionSyntax)))
                    {
                        var other = args.FirstOrDefault(a => !(Strip(a.Expression) is LambdaExpressionSyntax));
                        RefuseAt(other ?? (SyntaxNode)end, "PCS0550", other != null && IsComparer(model.GetTypeInfo(other.Expression).Type)
                            ? "`ToDictionary` can't take a comparer in simulated code. Remove it. Keys are compared by value."
                            : $"`ToDictionary` needs lambdas for its key and value: {(other != null ? $"`x => {other.Expression}(x)`" : "`ToDictionary(x => x.id, x => x.hp)`")}.");
                        return false;
                    }
                    foreach (var argument in args)
                        if (!ChainLambda(end, (LambdaExpressionSyntax)Strip(argument.Expression)))
                            return false;
                    return SetElement(end, (result as INamedTypeSymbol)?.TypeArguments.FirstOrDefault(), name);
                case "Aggregate":
                    if (args.Count == 1)
                        return FoldLambda(end, args[0].Expression, 2);
                    return FoldLambda(end, args[1].Expression, 2) && (args.Count == 2 || FoldLambda(end, args[2].Expression, 1));
            }
            return true;
        }

        // Whether an Aggregate's lambda is one the loop can be written with: a value of the total so far and the
        // element (or of the total, for what it gives at the end), worked out with nothing changed.
        bool FoldLambda(InvocationExpressionSyntax end, ExpressionSyntax given, int parameters)
        {
            if (!(Strip(given) is LambdaExpressionSyntax lambda) || !(model.GetSymbolInfo(lambda).Symbol is IMethodSymbol symbol) || symbol.Parameters.Length != parameters)
            {
                RefuseAt(given, "PCS0550", $"`Aggregate` needs a lambda: {(parameters == 2 ? $"`(total, item) => {given}(total, item)`" : $"`total => {given}(total)`")}.");
                return false;
            }
            if (LambdaBody(lambda) == null)
            {
                RefuseAt(lambda, "PCS0550", "`Aggregate` needs a single-expression lambda. Move the block to a method and write `(total, item) => ...`.");
                return false;
            }
            return ChangesAllowed(end, LambdaBody(lambda), "`Aggregate`", "Use a loop: `foreach (var item in ...) { total = ...; }`");
        }

        // What `Average` adds up: the selector's value, or the elements.
        ITypeSymbol Averaged(InvocationExpressionSyntax end)
        {
            if (!(model.GetSymbolInfo(end).Symbol is IMethodSymbol method))
                return null;
            if (method.Parameters.Length == 1 && method.Parameters[0].Type is INamedTypeSymbol selector && selector.TypeArguments.Length == 2)
                return selector.TypeArguments[1];
            return ElementOf(method.ReceiverType);
        }

        // The lines of one of these ends, around and in the loop: false where it is refused.
        bool MoreEndLines(string end, InvocationExpressionSyntax call, Element element, string into, string type, List<string> before, List<string> lines, List<string> after, SyntaxNode at)
        {
            var args = call.ArgumentList.Arguments;
            switch (end)
            {
                case "ElementAt": case "ElementAtOrDefault":
                {
                    string wanted = Kept(args[0].Expression, "place", false, at, before.Add), counted = ChainName("counted", at);
                    before.Add("mut int " + counted + " = 0;");
                    before.Add("mut " + type + " " + into + " = default;");
                    lines.Add("    if (" + counted + " == " + wanted + ")");
                    lines.Add("    {");
                    lines.Add("        " + into + " = " + element.Value + ";");
                    lines.Add("        break;");
                    lines.Add("    }");
                    lines.Add("    " + counted + " += 1;");
                    return true;
                }
                case "ToHashSet":
                    before.Add("mut " + type + " " + into + " = [];");
                    lines.Add("    " + into + ".Add(" + element.Value + ");");
                    return true;
                case "ToDictionary":
                {
                    // A key met again is given the later value (C# throws there)
                    string bodied(ArgumentSyntax argument)
                    {
                        var lambda = (LambdaExpressionSyntax)Strip(argument.Expression);
                        var parameter = ParameterOf(lambda, model);
                        if (!renamed.ContainsKey(parameter))
                            renamed[parameter] = element.Name;
                        return Expression(LambdaBody(lambda));
                    }
                    before.Add("mut " + type + " " + into + " = [];");
                    string key = bodied(args[0]), value = args.Count > 1 ? bodied(args[1]) : element.Value;
                    lines.Add("    " + into + "[" + key + "] = " + value + ";");
                    return true;
                }
                case "Aggregate":
                {
                    var fold = (LambdaExpressionSyntax)Strip(args[args.Count == 1 ? 0 : 1].Expression);
                    var parameters = ((IMethodSymbol)model.GetSymbolInfo(fold).Symbol).Parameters;
                    string total = args.Count == 3 ? ChainName("total", at) : into;
                    renamed[parameters[0]] = total;
                    if (!renamed.ContainsKey(parameters[1]))
                        renamed[parameters[1]] = element.Name;
                    if (args.Count == 1)
                    {
                        // The first element is where the total starts (C# throws where there is none)
                        string started = ChainName("started", at);
                        before.Add("mut " + type + " " + into + " = default;");
                        before.Add("mut bool " + started + " = false;");
                        string next = Expression(LambdaBody(fold));
                        lines.Add("    if (" + started + ") " + into + " = " + next + ";");
                        lines.Add("    else " + into + " = " + element.Value + ";");
                        lines.Add("    " + started + " = true;");
                        return true;
                    }
                    before.Add("mut " + (args.Count == 3 ? TypeName(parameters[0].Type, at) : type) + " " + total + " = " + Expression(args[0].Expression) + ";");
                    lines.Add("    " + total + " = " + Expression(LambdaBody(fold)) + ";");
                    if (args.Count == 3)
                    {
                        var given = (LambdaExpressionSyntax)Strip(args[2].Expression);
                        renamed[ParameterOf(given, model)] = total;
                        before.Add("mut " + type + " " + into + " = default;");
                        after.Add(into + " = " + Expression(LambdaBody(given)) + ";");
                    }
                    return true;
                }
            }
            return false;
        }

        // `Average`: a whole-number total in a long, a float or double one in a double, each divided by the count as
        // a double, as C# does (and the float nearest that, for floats). Of none it is 0 (C# throws).
        bool AverageLines(InvocationExpressionSyntax call, string said, string given, Element element, string into, string type, List<string> before, List<string> lines, List<string> after, SyntaxNode at)
        {
            var averaged = Averaged(call);
            if (!Totalled(averaged))
            {
                Unwritten(call, said);
                return false;
            }
            bool whole = averaged.SpecialType == SpecialType.System_Int32 || averaged.SpecialType == SpecialType.System_Int64;
            bool single = averaged.SpecialType == SpecialType.System_Single;
            string total = ChainName(into + "Total", at), counted = ChainName(into + "Count", at), value = given ?? element.Value;
            before.Add("mut " + (whole ? "long" : "double") + " " + total + " = 0;");
            before.Add("mut long " + counted + " = 0;");
            before.Add("mut " + type + " " + into + " = 0;");
            lines.Add("    " + total + " += " + (averaged.SpecialType == SpecialType.System_Int32 ? "long(" + value + ")" : single ? "double(" + value + ")" : value) + ";");
            lines.Add("    " + counted + " += 1;");
            string mean = (whole ? "double(" + total + ")" : total) + " / double(" + counted + ")";
            after.Add("if (" + counted + " > 0) " + into + " = " + (single ? "float(" + mean + ")" : mean) + ";");
            return true;
        }

        // `ElementAt` of a list or an array read as it is, and how many a list holds as a long: no loop. Null where
        // the chain is no such one.
        string MoreDirect(LinqChain chain, string name, bool list, bool counted, bool peek)
        {
            if (name == "ElementAt" && list && chain.End.ArgumentList.Arguments.Count == 1 && IsPlace(chain.Source) && Calm(chain.Source)
                && model.GetTypeInfo(chain.End.ArgumentList.Arguments[0].Expression).Type?.SpecialType == SpecialType.System_Int32)
                return peek ? "" : Expression(chain.Source) + "[" + Expression(chain.End.ArgumentList.Arguments[0].Expression) + "]";
            // (A place that isn't there gives the type's zero)
            if (name == "ElementAtOrDefault" && list && chain.End.ArgumentList.Arguments.Count == 1 && IsPlace(chain.Source) && Calm(chain.Source) && Strip(chain.End.ArgumentList.Arguments[0].Expression) is ExpressionSyntax place
                && (place is LiteralExpressionSyntax || place is IdentifierNameSyntax || IsPlace(place) && Calm(place)) && model.GetTypeInfo(place).Type?.SpecialType == SpecialType.System_Int32)
            {
                if (peek)
                    return "";
                string at = Expression(place), from = Expression(chain.Source);
                return "(" + (place is LiteralExpressionSyntax ? "" : at + " >= 0 && ") + at + " < " + from + ".count ? " + from + "[" + at + "] : default)";
            }
            if (name == "LongCount" && counted && chain.End.ArgumentList.Arguments.Count == 0)
                return peek ? "" : "long(" + Expression(chain.Source) + ".count)";
            return null;
        }

        // The parameters of a step's or an end's lambdas that name the element: an Aggregate's second (its first is
        // the total so far, and its last lambda's one is the total too).
        static IEnumerable<ISymbol> ElementParameters(SyntaxNode step, CachedModel m)
        {
            // A query's clause names the element by the query's range variable (Lowerer.Linq.Query.cs)
            if (!(step is InvocationExpressionSyntax call))
            {
                if (ClauseVariable(step, m) is ISymbol variable)
                    yield return variable;
                yield break;
            }
            bool fold = StepName(call, m) == "Aggregate";
            foreach (var argument in call.ArgumentList.Arguments)
                if (Strip(argument.Expression) is LambdaExpressionSyntax lambda && m.GetSymbolInfo(lambda).Symbol is IMethodSymbol symbol)
                {
                    if (symbol.Parameters.Length == 1 && !fold)
                        yield return symbol.Parameters[0];
                    else if (symbol.Parameters.Length == 2 && fold)
                        yield return symbol.Parameters[1];
                }
        }
    }
}
