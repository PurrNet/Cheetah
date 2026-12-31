// LINQ's steps over more than one sequence, or that make the element another: SelectMany and a
// query's second `from` (a loop inside the chain's loop, over what each row holds), Zip (a count along a second
// list), Chunk, Append, Prepend and DefaultIfEmpty (what the loop does after them, done once more before or after the
// loop, for one value), Union (Concat's second loop, with a set of what the loops have met), Except and Intersect (a
// set made before the loop), Cast and OfType of what a list holds, and SequenceEqual (a count along the second list).
// Each is the loops a person writes. GroupBy and Join are Lowerer.Linq.Group.cs.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A step that makes the element another: the steps after it name what it gives
        static bool Changes(string step) => step is "Select" or "SelectMany" or "Zip" or "Chunk" or "GroupBy" or "Join";

        // A loop inside the chain's loop, over what each row holds or is joined with
        static bool Nests(string step) => step is "SelectMany" or "Join";

        // What the loop does after the step, done once more for one value, before the loop or after it
        static bool Runs(string step) => step is "Append" or "Prepend" or "DefaultIfEmpty" or "Chunk";

        // A step whose chain is more than one loop: a loop inside it, a run once more, the loop again over a second
        // source, the groups' loop after the rows'. A `foreach` over such a chain, and `AddRange` of one, go through
        // the list it makes, but for a loop inside one with no `break` of its own (ChainForeach).
        static bool Spread(string step) => Nests(step) || Runs(step) || step is "Concat" or "Union" or "GroupBy";

        // Lines of a chain's loop that mark where a loop inside it starts (the lines after it are that loop's), and
        // where a step's value is run through the rest once more: `Finished` writes them out once the loop is closed
        const string NestMark = "\u0001nest ";
        const string RunMark = "\u0001run";

        // A step's value run through the steps after it once more: its kind, the line that names it there, and what
        // the run waits for
        sealed class RunOnce
        {
            public string Kind;
            public string Declared;
            public string Test;
        }

        // ---- Whether one stands where the simulation writes it ----

        // Whether one of these steps is one the simulation writes here, handed what it writes: said where not. Null
        // for any other step.
        bool? ManyStep(LinqChain chain, SyntaxNode step, string name, int place)
        {
            if (!(name is "SelectMany" or "Zip" or "Chunk" or "Append" or "Prepend" or "DefaultIfEmpty" or "Except" or "Intersect" or "Cast" or "OfType" or "Join" or "GroupBy"))
                return null;
            var call = step as InvocationExpressionSyntax;
            var args = call?.ArgumentList.Arguments ?? default;
            var before = chain.Steps.Take(place).ToList();
            // One that takes the rows in turn, after a sort: said as Take after one is (Lowerer.Linq.Steps.cs)
            if (InTurn(name) && before.Any(s => IsOrder(StepName(s, model))))
                return MoreStep(chain, step, name);
            // What the step is handed comes after the steps before it: a query's rows' element is their entity, read
            // through the World, which a step here would keep or hand on as a value
            bool rows = chain.Made == null && chain.Source != null && code != null && FoundSource(chain.Source, model, out _, out _) != null && !before.Any(s => Changes(StepName(s, model)));
            if (rows && !(name == "SelectMany" && args.Count < 2))
            {
                string first = name == "SelectMany" ? "Use `.SelectMany(e => e.parts)`" : $"Select values first with `.Select(e => e.hp).{name}(...)`";
                RefuseAt(step, "PCS0550", $"{Shown(step)} can't work on entities directly. {first}, or loop with `foreach (var e in FindAll<T>())`.");
                return false;
            }
            if (Runs(name))
            {
                var other = chain.Steps.FirstOrDefault(s => s != step && (Runs(StepName(s, model)) || Nests(StepName(s, model)) || StepName(s, model) is "Concat" or "Union"));
                if (other != null)
                {
                    RefuseAt(step, "PCS0550", $"`{name}` and `{StepName(other, model)}` can't be in the same query. Store one part in a local with `.ToList()` first.");
                    return false;
                }
            }
            switch (name)
            {
                // (A chain is split at its GroupBy before its loop is opened: Lowerer.Linq.Group.cs)
                case "GroupBy":
                    RefuseAt(step, "PCS0550", $"{Shown(step)} can't be used at this point. Store the query so far with `.ToList()`, then group that.");
                    return false;
                case "Join":
                    return JoinValid(chain, step);
                case "SelectMany":
                {
                    ExpressionSyntax inner;
                    if (step is FromClauseSyntax from)
                    {
                        if (from.Type != null)
                        {
                            RefuseAt(from.Type, "PCS0550", $"Remove the type from this `from`: `from {from.Identifier} in ...`.");
                            return false;
                        }
                        inner = from.Expression;
                    }
                    else
                    {
                        if (args.Count == 0 || args.Count > 2 || !ManyLambda(call, args[0].Expression, 1, "item => item.parts"))
                            return false;
                        if (args.Count == 2 && !ManyLambda(call, args[1].Expression, 2, "(item, part) => ..."))
                            return false;
                        inner = LambdaBody((LambdaExpressionSyntax)Strip(args[0].Expression));
                        if (!(ElementOf(model.GetTypeInfo(inner).Type) is ITypeSymbol) && model.GetTypeInfo(inner).Type?.SpecialType != SpecialType.System_String)
                        {
                            RefuseAt(inner, "PCS0550", $"`SelectMany` can't loop over `{Short(inner)}`. Use two nested `foreach` loops.");
                            return false;
                        }
                    }
                    if (FoundSource(inner, model, out _, out _) != null)
                    {
                        RefuseAt(inner, "PCS0550", $"`{Short(inner)}` can't be used inside another query. Use two nested `foreach` loops.");
                        return false;
                    }
                    return ChainSource(inner, model.GetTypeInfo(inner).Type) && SortAfterNest(chain, step);
                }
                case "Zip":
                {
                    // (`a.Zip(b, c)` is handed two sequences, where the selector's form is handed a sequence and a lambda)
                    if (args.Count > 2 || args.Count == 2 && (model.GetSymbolInfo(call).Symbol as IMethodSymbol)?.Parameters.LastOrDefault()?.Type.TypeKind != TypeKind.Delegate)
                    {
                        RefuseAt(call, "PCS0550", "`Zip` takes two sequences in simulated code. For three, use it twice: `a.Zip(b, (x, y) => (x, y)).Zip(c, (xy, z) => ...)`.");
                        return false;
                    }
                    if (args.Count == 0 || args.Count == 2 && !ManyLambda(call, args[1].Expression, 2, "(item, other) => ..."))
                        return false;
                    var other = Strip(args[0].Expression);
                    var type = HandedType(other) ?? model.GetTypeInfo(other).Type;
                    if (!(IsCollection(type, "List") || type is IArrayTypeSymbol) || FoundSource(other, model, out _, out _) != null)
                    {
                        RefuseAt(other, "PCS0550", $"`Zip` needs a list or an array. Store it in a local first: `var others = {Short(other)}.ToList();`");
                        return false;
                    }
                    return QuietPart(other);
                }
                case "Chunk":
                    if (args.Count != 1 || model.GetTypeInfo(args[0].Expression).Type?.SpecialType != SpecialType.System_Int32)
                        return false;
                    return QuietPart(args[0].Expression);
                case "Append": case "Prepend":
                    return args.Count == 1 && QuietPart(args[0].Expression);
                case "DefaultIfEmpty":
                    return args.Count == 0 || QuietPart(args[0].Expression);
                case "Except": case "Intersect":
                {
                    if (args.Count != 1)
                    {
                        RefuseAt(args.Count > 1 ? args[1] : (SyntaxNode)call, "PCS0550", $"`{name}` can't take a comparer in simulated code. Remove it, or compare a field: `.Select(x => x.id).{name}(...)`.");
                        return false;
                    }
                    if (!SetElement(step, ElementOf(model.GetTypeInfo(step).Type), name))
                        return false;
                    var other = Strip(args[0].Expression);
                    bool found = FoundSource(other, model, out _, out _) != null;
                    if (found || ChainOf(other, model) != null && RangeOf(other) == null)
                    {
                        RefuseAt(other, "PCS0550", $"`{name}` needs a stored collection. Write `var others = {Short(other)}.ToHashSet();` first.");
                        return false;
                    }
                    return ChainSource(other, model.GetTypeInfo(other).Type) && QuietPart(other);
                }
                case "Cast": case "OfType":
                {
                    // Of what the list holds as it is: nothing to do. A number or a struct is no other type, and a
                    // text is never missing
                    var to = CastTo(step);
                    // `Enum.GetValues(typeof(Kind))`, which C# gives as an array of no type it says, holds them
                    var held = place == 0 && chain.Source != null && EveryValue(chain.Source, model) is INamedTypeSymbol every ? every : ElementBefore(chain, place);
                    if (to != null && held != null && Same(to, held) && (held.IsValueType || IsText(held)))
                        return true;
                    // A list of a class's references, as the class, and a list of the simulation's objects (a GameObject,
                    // a Transform: Identity.Collections), as what they are: each as it is (`OfType` passes over the missing)
                    if (to != null && held != null && Same(to, held) && (IsIdentity(held) || IsEntityObject(held)))
                        return true;
                    // Resources, of which `OfType` keeps those of a class (ScriptableObjects.Families)
                    if (AssetsAlike(held, to))
                        return true;
                    // Unity's objects (Lowerer.Identity.Collections.cs): a GameObject or a Transform is never a component
                    if (IsIdentity(to) && IsEntityObject(held))
                    {
                        RefuseAt(step, "PCS0550", $"A {held.Name} is never a `{to.Name}`, so this finds nothing. Use `objects.Select(o => o.GetComponent<{to.Name}>()).Where(x => x != null)`.");
                        return false;
                    }
                    RefuseAt(step, "PCS0550", $"{Shown(step)} isn't supported in simulated code. {(held != null && Same(to, held) ? "Remove it." : StepName(step, model) == "OfType" && to is INamedTypeSymbol wanted && IsDataClass(wanted) ? $"Keep those that are one: `.Where(x => x is {to.Name})`." : "Convert each item instead: `.Select(x => (long)x)`.")}");
                    return false;
                }
            }
            return true;
        }

        // The element a chain's steps give before its step at `place`.
        ITypeSymbol ElementBefore(LinqChain chain, int place)
        {
            var head = new LinqChain { Source = chain.Source, Made = chain.Made, MadeElement = chain.MadeElement };
            head.Steps.AddRange(chain.Steps.Take(place));
            return ElementAfter(head);
        }

        // A query sorted after a second `from` (or a `join`) sorts what both range variables name, which no list the
        // simulation sorts holds: one read for its first is one loop (the best row), and any other said.
        bool SortAfterNest(LinqChain chain, SyntaxNode step)
        {
            if (!(step is QueryClauseSyntax))
                return true;
            var sort = chain.Steps.Skip(chain.Steps.IndexOf(step) + 1).FirstOrDefault(s => s is OrderingSyntax);
            if (sort == null)
                return true;
            string end = chain.End == null ? null : Written(EndName(chain.End, model));
            if (end is "First" or "FirstOrDefault" or "Last" or "LastOrDefault" && !chain.Steps.Skip(chain.Steps.IndexOf(sort) + 1).Any(s => InTurn(StepName(s, model))))
                return true;
            RefuseAt(sort, "PCS0550", "This query can't sort here. Store the result first, then sort it: `var found = (from ... select ...).ToList(); found.Sort(...);`");
            return false;
        }

        // Whether a step's lambda of `parameters` values is one the loop can be written with: said where not.
        bool ManyLambda(InvocationExpressionSyntax step, ExpressionSyntax given, int parameters, string shape)
        {
            string name = StepName(step, model);
            if (!(Strip(given) is LambdaExpressionSyntax lambda) || !(model.GetSymbolInfo(lambda).Symbol is IMethodSymbol symbol) || symbol.Parameters.Length != parameters)
            {
                RefuseAt(given, "PCS0550", $"`{name}` needs a lambda: `{shape}`.");
                return false;
            }
            if (LambdaBody(lambda) == null)
            {
                RefuseAt(lambda, "PCS0550", $"`{name}` needs a single-expression lambda. Move the block to a method and write `{shape}`.");
                return false;
            }
            var inner = lambda.Body.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>()
                .FirstOrDefault(c => model.GetSymbolInfo(c).Symbol is IMethodSymbol m && IsQuery(m) && !OverGroup(c));
            if (inner != null)
            {
                RefuseAt(inner, "PCS0550", $"`{Short(inner)}` is a query inside `{name}`. Use two nested `foreach` loops, or move it to a method.");
                return false;
            }
            if (!ChainQuiet(lambda.Body, lambdas: GroupsIn(lambda.Body)))
            {
                RefuseAt(lambda, "PCS0550", DevicesInChain(lambda.Body, $"`{name}`'s lambda") ?? $"The lambda in `{name}` changes something, which a query can't do in simulated code. Use a loop: `foreach (var item in ...) {{ ... }}`");
                return false;
            }
            return true;
        }

        // ---- Their lines in the loop ----

        // A name of the element a step makes: the `foreach`'s own where it is the last such step, the next lambda's
        // parameter's, or `fallback`.
        string NextElement(LinqChain chain, List<SyntaxNode> steps, int i, string wanted, string fallback)
        {
            bool last = !steps.Skip(i + 1).Any(later => Changes(StepName(later, model)));
            var next = steps.Skip(i + 1).Where(later => !(later is QueryClauseSyntax || later is SelectOrGroupClauseSyntax || later is OrderingSyntax)).Select(StepParameter).FirstOrDefault(p => p != null)
                ?? (last && chain.End != null && LambdaOf(chain.End) is LambdaExpressionSyntax endLambda ? ParameterOf(endLambda, model) : null);
            return last && wanted != null ? wanted : ChainName(next?.Name ?? fallback, steps[i], own: next != null);
        }

        static bool Plain(string name) => name.All(c => char.IsLetterOrDigit(c) || c == '_');

        // One of these steps' lines: true where it was one. `element` becomes what it makes.
        bool ManyLines(LinqChain chain, List<SyntaxNode> steps, int i, ref Element element, List<string> lines, OpenLoop loop, string wanted)
        {
            var step = steps[i];
            string name = StepName(step, model);
            var call = step as InvocationExpressionSyntax;
            var args = call?.ArgumentList.Arguments ?? default;
            // A run names the element anew: as a local of the loop's, where it is a part of one (a dictionary's key)
            if (Runs(name) && !Plain(element.Name))
            {
                string local = ChainName("item", step);
                lines.Add("    var " + local + " = " + element.Value + ";");
                element = new Element { Name = local };
            }
            switch (name)
            {
                case "SelectMany":
                    element = ManyLoop(chain, steps, i, element, lines, loop, wanted);
                    return true;
                case "Join":
                    element = JoinLoop(chain, steps, i, element, lines, loop, wanted);
                    return true;
                case "Zip":
                {
                    string other = Kept(args[0].Expression, "others", loop.Bodied, step, line => Before(loop, lines, line));
                    string zipped = ChainName("zipped", step);
                    Before(loop, lines, "mut int " + zipped + " = 0;");
                    var selector = args.Count == 2 ? model.GetSymbolInfo(Strip(args[1].Expression)).Symbol as IMethodSymbol : null;
                    string second = ChainName(selector?.Parameters[1].Name ?? "other", args[0], own: selector != null);
                    lines.Add("    if (" + zipped + " >= " + other + ".count) break;");
                    lines.Add("    var " + second + " = " + other + "[" + zipped + "];");
                    lines.Add("    " + zipped + " += 1;");
                    string value;
                    if (selector != null)
                    {
                        renamed[selector.Parameters[0]] = element.Name;
                        renamed[selector.Parameters[1]] = second;
                        value = Expression(LambdaBody((LambdaExpressionSyntax)Strip(args[1].Expression)));
                    }
                    else
                        value = TupleType((INamedTypeSymbol)ElementOf(model.GetTypeInfo(call).Type), call) + " { Item1 = " + element.Value + ", Item2 = " + second + " }";
                    string made = NextElement(chain, steps, i, wanted, "pair");
                    lines.Add("    var " + made + " = " + value + ";");
                    element = new Element { Name = made };
                    return true;
                }
                case "Chunk":
                {
                    string size = Kept(args[0].Expression, "size", loop.Bodied, step, line => Before(loop, lines, line));
                    string chunk = ChainName("chunk", step);
                    var made = NextElement(chain, steps, i, wanted, "part");
                    Before(loop, lines, "mut " + TypeName(ElementOf(model.GetTypeInfo(call).Type), step) + " " + chunk + " = [];");
                    lines.Add("    " + chunk + ".Add(" + element.Value + ");");
                    lines.Add("    if (" + chunk + ".count < " + size + ") continue;");
                    lines.Add("    var " + made + " = " + chunk + ";");
                    lines.Add("    " + chunk + " = [];");
                    lines.Add(RunMark);
                    loop.Extra = new RunOnce { Kind = name, Declared = "var " + made + " = " + chunk + ";", Test = chunk + ".count > 0" };
                    element = new Element { Name = made };
                    return true;
                }
                case "Append": case "Prepend":
                {
                    string value = Kept(args[0].Expression, name == "Append" ? "appended" : "prepended", loop.Bodied, step, line => Before(loop, lines, line));
                    lines.Add(RunMark);
                    loop.Extra = new RunOnce { Kind = name, Declared = "var " + element.Name + " = " + value + ";" };
                    return true;
                }
                case "DefaultIfEmpty":
                {
                    string passed = ChainName("passed", step);
                    string declared = args.Count == 1
                        ? "var " + element.Name + " = " + Kept(args[0].Expression, "fallback", loop.Bodied, step, line => Before(loop, lines, line)) + ";"
                        : TypeName(ElementOf(model.GetTypeInfo(call).Type), step) + " " + element.Name + " = default;";
                    Before(loop, lines, "mut bool " + passed + " = false;");
                    lines.Add("    " + passed + " = true;");
                    lines.Add(RunMark);
                    loop.Extra = new RunOnce { Kind = name, Declared = declared, Test = "!" + passed };
                    return true;
                }
                case "Union":
                {
                    // Concat's second loop (Joined), with a set of what both have met: each once, in the order met
                    string seen = ChainName("seen", step);
                    Before(loop, lines, "mut Set<" + KeyName(ElementOf(model.GetTypeInfo(step).Type), step) + "> " + seen + " = [];");
                    lines.Add("    if (!" + seen + ".Add(" + element.Value + ")) continue;");
                    return true;
                }
                // (Else a set of those met: Lowerer.Linq.Steps.cs)
                case "Distinct" when TwiceNoMatter(chain, steps, i):
                    return true;
                case "Except": case "Intersect":
                {
                    // .NET's: a set of the second, and the first's element taken where adding it is new (Except) or
                    // where removing it finds it (Intersect), so each comes once, in the first's order. Where none
                    // comes twice, or twice is no matter, it's asked alone, and a set the code has is read as it is
                    var other = Strip(args[0].Expression);
                    var otherType = HandedType(other) ?? model.GetTypeInfo(other).Type;
                    string set = ChainName(name == "Except" ? "excluded" : "shared", step);
                    string key = KeyName(ElementOf(model.GetTypeInfo(step).Type), step);
                    bool asked = TwiceNoMatter(chain, steps, i);
                    if (IsCollection(otherType, "HashSet"))
                    {
                        string held = Expression(other);
                        if (asked && loopApart && Simple(held))
                            set = held;
                        else
                            Before(loop, lines, (asked ? "var " : "mut Set<" + key + "> ") + set + " = " + held + ";");
                    }
                    else
                    {
                        Before(loop, lines, "mut Set<" + key + "> " + set + " = [];");
                        var header = new List<string>();
                        string each = ChainName("other", step);
                        ChainHeader(new LinqChain { Source = other }, other, header, RangeOf(other) != null ? null : Expression(other), each, false, null, new OpenLoop());
                        foreach (var line in header)
                            Before(loop, lines, line);
                        Before(loop, lines, "    " + set + ".Add(" + each + ");");
                        Before(loop, lines, "}");
                    }
                    lines.Add(asked
                        ? "    if (" + (name == "Except" ? "" : "!") + set + ".Has(" + element.Value + ")) continue;"
                        : "    if (!" + set + (name == "Except" ? ".Add(" : ".Remove(") + element.Value + ")) continue;");
                    return true;
                }
                case "Cast": case "OfType":
                    if (AssetsAlike(ElementBefore(chain, i), CastTo(step)))
                    {
                        if (name == "OfType")
                            lines.Add("    if (!(" + AssetIs(ElementBefore(chain, i), (INamedTypeSymbol)CastTo(step), element.Value) + ")) continue;");
                        return true;
                    }
                    // Of a class's references, `OfType` passes over the ones never set (`null`, which is no entity),
                    // as C#'s `is` does; anything else is the element as it is
                    if (name == "OfType" && (IsIdentity(ElementBefore(chain, i)) || IsEntityObject(ElementBefore(chain, i))))
                        lines.Add("    if (" + element.Value + " == default) continue;");
                    return true;
            }
            return false;
        }

        // Whether the loop being written works a value out into a local of its own (ChainWritten): nothing in it changes
        // what the chain reads, as the body of a `foreach` or an add to a list of the code's could
        bool loopApart;

        // Whether a step that gives each value once (`Distinct`, `Except`, `Intersect`) needs no set of those it has
        // met: none reaches it twice (a set's own values, or those of such a step before), or what follows comes out the
        // same where one does (`Any`, `Contains`, the first, the least, a set).
        bool TwiceNoMatter(LinqChain chain, List<SyntaxNode> steps, int i)
        {
            for (int k = i - 1; ; k--)
            {
                if (k < 0)
                {
                    if (chain.Source != null && chain.Made == null && IsCollection(HandedType(chain.Source) ?? model.GetTypeInfo(chain.Source).Type, "HashSet"))
                        return true;
                    break;
                }
                string before = StepName(steps[k], model);
                if (before is "Distinct" or "Except" or "Intersect" or "Union")
                    return true;
                if (!(before is "Where" or "AsEnumerable" or "Take" or "Skip" or "TakeWhile" or "SkipWhile"))
                    break;
            }
            return loopApart && chain.End != null && steps.Skip(i + 1).All(step => StepName(step, model) is "Where" or "Select" or "AsEnumerable")
                && Written(EndName(chain.End, model)) is "Any" or "All" or "Contains" or "First" or "FirstOrDefault" or "Min" or "Max" or "MinBy" or "MaxBy" or "ToHashSet";
        }

        // The type `Cast<T>()`, `OfType<T>()` or a query's `from T x in` names.
        ITypeSymbol CastTo(SyntaxNode step) =>
            step is FromClauseSyntax typed ? model.GetTypeInfo(typed.Type).Type : (model.GetSymbolInfo(step).Symbol as IMethodSymbol)?.TypeArguments.FirstOrDefault();

        // Whether a chain's `Select` gives entities because its lambda does, `Select(u => u.gameObject)` (IsEntityValue's
        // hook, Identity.Objects): each is an entity's object as the lambda's value is, and the steps after it
        // (`Distinct`, `First`) give some of them (Identity.Active.Handed, FoundElement)
        bool SelectsEntities(InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m) =>
            IsLinq(method) && method.ReducedFrom != null && method.Name == "Select" && call.ArgumentList.Arguments.Count == 1
            && call.ArgumentList.Arguments[0].Expression is AnonymousFunctionExpressionSyntax lambda && lambda.ExpressionBody is ExpressionSyntax body
            && IsEntityValue(body, m);


        // `SelectMany(x => x.parts)`, or a query's second `from p in x.parts`: a loop over what the row holds, inside
        // the chain's loop, which the steps after it are in (`Finished` closes it where the chain's loop closes).
        Element ManyLoop(LinqChain chain, List<SyntaxNode> steps, int i, Element outer, List<string> lines, OpenLoop loop, string wanted)
        {
            var step = steps[i];
            ExpressionSyntax inner;
            ISymbol variable = null;
            LambdaExpressionSyntax result = null;
            string named;
            if (step is FromClauseSyntax from)
            {
                inner = from.Expression;
                variable = model.GetDeclaredSymbol(from);
                named = ChainName(from.Identifier.ValueText, inner, own: true);
            }
            else
            {
                var args = ((InvocationExpressionSyntax)step).ArgumentList.Arguments;
                var collection = (LambdaExpressionSyntax)Strip(args[0].Expression);
                inner = LambdaBody(collection);
                if (ParameterOf(collection, model) is IParameterSymbol of && !renamed.ContainsKey(of))
                    renamed[of] = outer.Name;
                if (args.Count == 2)
                {
                    result = (LambdaExpressionSyntax)Strip(args[1].Expression);
                    var two = ((IMethodSymbol)model.GetSymbolInfo(result).Symbol).Parameters;
                    renamed[two[0]] = outer.Name;
                    variable = two[1];
                    named = ChainName(two[1].Name, inner, own: true);
                }
                else
                    named = NextElement(chain, steps, i, wanted, "part");
            }
            var header = new List<string>();
            string within = RangeOf(inner) != null ? null : Expression(inner);
            if (within != null && Grows(within))
            {
                string kept = ChainName("within", step);
                lines.Add("    List<" + TypeName(ElementOf(model.GetTypeInfo(inner).Type), step) + "> " + kept + " = " + within + ";");
                within = kept;
            }
            ChainHeader(new LinqChain { Source = inner }, inner, header, within, named, false, null, new OpenLoop());
            foreach (var line in header)
                lines.Add("    " + line);
            lines.Add(NestMark + ChainName("ended", step));
            if (variable != null)
                renamed[variable] = named;
            if (result == null)
                return new Element { Name = named };
            string value = Expression(LambdaBody(result));
            string selected = NextElement(chain, steps, i, wanted, LastName(LambdaBody(result)) ?? "value");
            lines.Add("    var " + selected + " = " + value + ";");
            return new Element { Name = selected };
        }

        // ---- The loops the marks stand for ----

        // A chain's loop, closed (its `}` the last of `lines`), with what its marks stand for written out: each loop
        // inside it closed where the chain's loop closes, a `break` that ends the chain ending both; a step's value
        // run through the steps after it once more, before the loop or after it.
        List<string> Finished(List<string> lines, OpenLoop loop, SyntaxNode at)
        {
            var declared = new List<string>();
            for (int m = lines.Count - 1; m > loop.End - 1; m--)
            {
                if (!lines[m].StartsWith(NestMark, StringComparison.Ordinal))
                    continue;
                string ended = lines[m].Substring(NestMark.Length);
                int close = lines.Count - 1;
                var inner = new List<string>();
                bool ends = Ended(lines.GetRange(m + 1, close - m - 1), ended, inner);
                var body = inner.Select(line => "    " + line).ToList();
                body.Add("    }");
                if (ends)
                {
                    body.Add("    if (" + ended + ") break;");
                    declared.Insert(0, "mut bool " + ended + " = false;");
                }
                lines.RemoveRange(m, close - m);
                lines.InsertRange(m, body);
            }
            lines.InsertRange(loop.At, declared);
            loop.At += declared.Count;
            loop.End += declared.Count;
            int run = lines.IndexOf(RunMark);
            return run < 0 ? lines : Ran(lines, run, loop, at);
        }

        static bool Breaks(string line)
        {
            string text = line.TrimStart();
            return text == "break;" || text.StartsWith("if (", StringComparison.Ordinal) && text.EndsWith(") break;", StringComparison.Ordinal);
        }

        // `region` into `into`, each `break` in it setting `ended` first: true where there is one.
        static bool Ended(List<string> region, string ended, List<string> into)
        {
            bool any = false;
            foreach (var line in region)
            {
                string text = line.TrimStart(), indent = line.Substring(0, line.Length - text.Length);
                if (text == "break;")
                {
                    into.Add(indent + ended + " = true;");
                    into.Add(line);
                    any = true;
                }
                else if (text.StartsWith("if (", StringComparison.Ordinal) && text.EndsWith(") break;", StringComparison.Ordinal))
                {
                    into.Add(indent + text.Substring(0, text.Length - " break;".Length));
                    into.Add(indent + "{");
                    into.Add(indent + "    " + ended + " = true;");
                    into.Add(indent + "    break;");
                    into.Add(indent + "}");
                    any = true;
                }
                else
                    into.Add(line);
            }
            return any;
        }

        // The run of `Append`, `Prepend`, `DefaultIfEmpty` and `Chunk`'s last part: what the loop does after the step's
        // mark, once more for one value, in a loop of one turn (a `continue` or a `break` of the steps leaves it).
        // After the loop where the chain didn't end in it (a `break` after the mark: what was sought is found), or
        // before it for `Prepend`, which then ends the chain where it ends.
        List<string> Ran(List<string> lines, int run, OpenLoop loop, SyntaxNode at)
        {
            var extra = loop.Extra;
            lines.RemoveAt(run);
            int close = lines.Count - 1;
            var rest = lines.GetRange(run, close - run);
            string ended = extra.Kind != "DefaultIfEmpty" && rest.Any(Breaks) ? ChainName("ended", at) : null;
            if (ended != null && extra.Kind != "Prepend")
            {
                var main = new List<string>();
                Ended(rest, ended, main);
                lines.RemoveRange(run, close - run);
                lines.InsertRange(run, main);
            }
            string once = ChainName("once", at);
            var block = new List<string>
            {
                "for (int " + once + " = 0; " + once + " < 1; " + once + "++)",
                "{",
                "    " + extra.Declared,
            };
            if (ended != null && extra.Kind == "Prepend")
            {
                var given = new List<string>();
                Ended(rest, ended, given);
                block.AddRange(given);
            }
            else
                block.AddRange(rest);
            block.Add("}");
            var tests = new List<string>();
            if (extra.Test != null)
                tests.Add(extra.Test);
            if (ended != null && extra.Kind != "Prepend")
                tests.Add("!" + ended);
            if (tests.Count > 0)
                block = new[] { "if (" + string.Join(" && ", tests) + ")", "{" }.Concat(block.Select(line => "    " + line)).Append("}").ToList();
            if (ended != null)
            {
                lines.Insert(loop.At, "mut bool " + ended + " = false;");
                loop.At++;
                loop.End++;
            }
            if (extra.Kind != "Prepend")
            {
                lines.AddRange(block);
                return lines;
            }
            // Before the loop, which runs where the run didn't end the chain
            var looped = lines.Skip(loop.At).ToList();
            var written = lines.Take(loop.At).Concat(block).ToList();
            if (ended == null)
                return written.Concat(looped).ToList();
            written.Add("if (!" + ended + ")");
            written.Add("{");
            written.AddRange(looped.Select(line => "    " + line));
            written.Add("}");
            return written;
        }

        // A line that declares a local of a step's: its name
        static readonly Regex DeclaredLocal = new Regex(@"^\s*(?!(?:else|return|mut|if|for|foreach|while)\b)[\w<>\[\],.]+ ([A-Za-z_]\w*) = [^=].*;$");

        // A chain's loop with the locals its steps declare that nothing after reads taken out: a Select's value that a
        // Count never reads, the part a Chunk gives a Count. What they work out changes nothing (a step's lambda is
        // weighed so): the line is all there is of them.
        static List<string> Unread(List<string> lines)
        {
            for (bool removed = true; removed;)
            {
                removed = false;
                foreach (var name in lines.Select(line => DeclaredLocal.Match(line)).Where(m => m.Success).Select(m => m.Groups[1].Value).Distinct().ToList())
                {
                    var word = new Regex(@"\b" + Regex.Escape(name) + @"\b");
                    bool declares(string line) => DeclaredLocal.Match(line) is Match d && d.Success && d.Groups[1].Value == name;
                    if (lines.Any(line => declares(line) ? word.IsMatch(line.Substring(line.IndexOf(" = ", StringComparison.Ordinal) + 3)) : word.IsMatch(line)))
                        continue;
                    lines.RemoveAll(declares);
                    removed = true;
                }
            }
            return lines;
        }

        // ---- A `foreach` over one, and `AddRange` of one ----

        // A chain's lines as ChainOpen wrote them, for a `foreach` whose body is the loop's: each loop inside the chain's
        // opened where its mark is, the lines after it a level in. How many there are, for the body to close.
        static int Opened(List<string> lines, OpenLoop loop)
        {
            int inner = 0;
            for (int m = lines.Count - 1; m >= loop.End; m--)
            {
                if (!lines[m].StartsWith(NestMark, StringComparison.Ordinal))
                    continue;
                for (int l = m + 1; l < lines.Count; l++)
                    lines[l] = "    " + lines[l];
                lines.RemoveAt(m);
                inner++;
            }
            return inner;
        }

        // Whether a `foreach` over a chain with a loop inside its own is those loops with the body in the inner one: where
        // nothing else in it is more than one loop, and the body has no `break` of its own (which would end the inner
        // loop alone).
        bool Nested(LinqChain chain, CommonForEachStatementSyntax fe) =>
            chain.Steps.Any(step => Nests(StepName(step, model))) && chain.Steps.All(step => !Spread(StepName(step, model)) || Nests(StepName(step, model)))
            && !BreaksOut(fe);

        static bool BreaksOut(CommonForEachStatementSyntax fe) =>
            fe.Statement.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax || n is LocalFunctionStatementSyntax)).OfType<BreakStatementSyntax>()
                .Any(b => b.Ancestors().FirstOrDefault(a => a is CommonForEachStatementSyntax || a is ForStatementSyntax || a is WhileStatementSyntax || a is DoStatementSyntax
                    || a is SwitchStatementSyntax) == fe);

        // `list.AddRange(chain)` where the chain is more than one loop (a loop inside it, a value run once more, a
        // second source with a set of what both have met): its loops, with the add where a row reaches the end, and no
        // list between (Lowerer.Collections.cs, `Each`). False where it is no such chain, or reads what it adds to.
        bool SpreadEach(string on, string verb, ExpressionSyntax other, int depth)
        {
            if (!(ChainOf(other, model) is LinqChain chain) || !ChainLooped(chain))
                return false;
            // (The groups are made before their loop adds: Lowerer.Linq.Group.cs)
            if (chain.Steps.Any(step => StepName(step, model) == "GroupBy"))
                return GroupEach(chain, on, verb, other, depth);
            if (!chain.Steps.Any(step => Spread(StepName(step, model))) || chain.Steps.Any(step => IsOrder(StepName(step, model)))
                || RangeOf(chain.Source) == null && Expression(chain.Source) == on)
                return false;
            if (!SpreadInPlace(chain, on))
                return false;
            var steps = new LinqChain { Source = chain.Source, Query = chain.Query };
            steps.Steps.AddRange(chain.Steps);
            AddEach(steps, on, verb, other, depth);
            return true;
        }

        // `a.Concat(b)`, `a.Union(b)`: the second is worked out where the first's were added already (one that is a chain
        // of its own has its loop before the line, and the whole is made first)
        bool SpreadInPlace(LinqChain chain, string on) => !(StepName(chain.Steps[0], model) is "Concat" or "Union")
            || !JoinedTo(chain).Any(other => RangeOf(other) == null && (ChainOf(other, model) != null || Expression(other).Contains(on)));

        // A chain's loops, with the add where a row reaches the end.
        void AddEach(LinqChain chain, string on, string verb, ExpressionSyntax other, int depth)
        {
            List<string> first = new List<string>(), lines = new List<string>();
            WithAhead(other, first, () =>
            {
                grows = on;
                var element = ChainOpen(chain, lines, null, other);
                if (element != null)
                {
                    var loop = opened;
                    lines.Add("    " + on + "." + verb + "(" + element.Value + ");");
                    lines.Add("}");
                    lines = Finished(lines, loop, other);
                    if (chain.Steps.Count > 0 && StepName(chain.Steps[0], model) is "Concat" or "Union")
                        lines = Joined(chain, lines, loop, other);
                }
                else
                    lines.Clear();
                grows = null;
                return "";
            });
            foreach (var line in first.Concat(lines))
                Line(depth, line);
        }

        // ...of one whose steps after `held`, its last sort, `Reverse` or GroupBy, read the list it's added to. C# has a
        // sort's list before it gives the first item, and works the steps after it out as each is asked for. False where
        // the chain is one loop, or a grouping and one, as it is.
        bool AddRest(LinqChain chain, int held, bool early, string on, string verb, ExpressionSyntax other, int depth)
        {
            string last = held < 0 ? "" : StepName(chain.Steps[held], model);
            int grouped = chain.Steps.FindLastIndex(step => StepName(step, model) == "GroupBy");
            // (The groups' own sort: Lowerer.Linq.Group.cs, `GroupOrdered`)
            bool groups = last == "GroupBy" || grouped >= 0 && held > grouped && !chain.Steps.Take(held).Skip(grouped + 1).Any(step => Changes(StepName(step, model)));
            // Groups of groups are made from a list of what the first ones gave
            bool again = groups && chain.Steps.Take(grouped).Any(step => StepName(step, model) == "GroupBy");
            bool whole = groups && !again || last == "Reverse" && !early;
            bool copied = held < 0 && chain.Source != null && RangeOf(chain.Source) == null && Expression(chain.Source) == on;
            if (whole || held < 0 && !copied && !(StepName(chain.Steps[0], model) is "Concat" or "Union"))
                return false;
            var tail = chain;
            if (held >= 0)
            {
                LinqChain head;
                (head, tail) = Parted(chain, again ? grouped : held + 1);
                // (Entities that are found and sorted are read by their row, which a list of them doesn't have)
                if (head.Source != null && code != null && FoundSource(head.Source, model, out _, out _) != null && !head.Steps.Any(step => Changes(StepName(step, model))))
                    return false;
                tail.Made = ChainName(again ? "grouped" : "sorted", other);
                var made = ChainLinesFirst(head, tail.Made, other, list: true);
                if (made == null)
                    return true;
                foreach (var line in made)
                    Line(depth, line);
            }
            else if (copied)
            {
                tail = new LinqChain { Query = chain.Query, Made = ChainName("before", other), MadeElement = ElementOf(model.GetTypeInfo(chain.Source).Type) };
                tail.Steps.AddRange(chain.Steps);
                Line(depth, "var " + tail.Made + " = " + on + ";");
            }
            if (again)
                return GroupEach(tail, on, verb, other, depth);
            AddEach(tail, on, verb, other, depth);
            return true;
        }

        // The list a chain's loop adds to: what C# works out before the first is added is kept in a local then, where it
        // is that list or read of it.
        string grows;

        bool Grows(string text) => grows != null && Regex.IsMatch(text, @"(?<![\w.])" + Regex.Escape(grows) + @"\b");

        // What a `foreach` over a chain that is more than one loop is told, where its rows are made a list first. Null
        // where it is no such one.
        string SpreadHint(LinqChain chain, SyntaxNode at)
        {
            var spread = chain.Steps.FirstOrDefault(step => Spread(StepName(step, model)));
            if (spread == null)
                return null;
            string name = StepName(spread, model);
            string why = Nests(name) ? "Use two nested `foreach` loops"
                : name == "Union" ? "Use one `foreach` for each source, with the shared code in a method"
                : $"Run the loop first, then handle {(name == "Chunk" ? "the last part" : "the extra value")} separately";
            return $"`{Short(at)}` is copied into a list each time this line runs. {why} to avoid the copy.";
        }

        // ---- `SequenceEqual` ----

        // Whether `a.SequenceEqual(b)` is one the simulation writes: `b` read by place, elements compared by value.
        bool SequenceValid(InvocationExpressionSyntax end)
        {
            var args = end.ArgumentList.Arguments;
            if (args.Count != 1)
            {
                RefuseAt(args.Count > 1 ? args[1] : (SyntaxNode)end, "PCS0550", "`SequenceEqual` can't take a comparer in simulated code. Remove it, or compare a field: `.Select(x => x.id).ToList()` on both.");
                return false;
            }
            var other = Strip(args[0].Expression);
            var type = HandedType(other) ?? model.GetTypeInfo(other).Type;
            if (!(IsCollection(type, "List") || type is IArrayTypeSymbol) || FoundSource(other, model, out _, out _) != null)
            {
                RefuseAt(other, "PCS0550", $"`SequenceEqual` needs a list or an array. Store it in a local first: `var others = {Short(other)}.ToList();`");
                return false;
            }
            var element = ElementOf(type);
            if (!Equated(element))
            {
                RefuseAt(end, "PCS0550", $"`SequenceEqual` can't compare `{element?.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)}` values. Compare a field instead: `.Select(x => x.id).ToList()` on both.");
                return false;
            }
            return QuietPart(other);
        }

        bool Equated(ITypeSymbol type) =>
            type != null && (Ordered(type) || IsText(type) || type.SpecialType == SpecialType.System_Boolean || type.SpecialType == SpecialType.System_Int16
                || IsIdentity(type) || IsPurr(type, "Entity") || IsPurr(type, "LocalEntity") || IsPurr(type, "PlayerID"));

        // `a == b` as .NET's `Equals` of the element's type: of floats, NaN equals NaN.
        static string EqualText(string a, string b, ITypeSymbol type) =>
            type.SpecialType == SpecialType.System_Single || type.SpecialType == SpecialType.System_Double
                ? "(" + a + " == " + b + " || " + a + " != " + a + " && " + b + " != " + b + ")"
                : a + " == " + b;

        // The lines of `SequenceEqual`: false at the first element that differs, or where one runs out first.
        void SequenceLines(InvocationExpressionSyntax end, Element element, string into, List<string> before, List<string> lines, List<string> after, SyntaxNode at)
        {
            var other = Strip(end.ArgumentList.Arguments[0].Expression);
            var type = ElementOf(HandedType(other) ?? model.GetTypeInfo(other).Type);
            string others = Kept(other, "others", false, at, before.Add);
            string matched = ChainName("matched", at);
            before.Add("mut bool " + into + " = true;");
            before.Add("mut int " + matched + " = 0;");
            lines.Add("    if (" + matched + " >= " + others + ".count || !" + (type.SpecialType is SpecialType.System_Single or SpecialType.System_Double ? "" : "(")
                + EqualText(element.Value, others + "[" + matched + "]", type) + (type.SpecialType is SpecialType.System_Single or SpecialType.System_Double ? "" : ")") + ")");
            lines.Add("    {");
            lines.Add("        " + into + " = false;");
            lines.Add("        break;");
            lines.Add("    }");
            lines.Add("    " + matched + " += 1;");
            after.Add("if (" + matched + " < " + others + ".count) " + into + " = false;");
        }
    }
}
