// A list made of a stored list's own elements, whose elements are then changed, read as the list of their places:
//
//     var top = items.OrderByDescending(i => i.count).Take(2).ToList();
//     foreach (var t in top) t.count++;
//
// In C# `top` holds the very objects `items` does. The simulation keeps each once, in `items`, so `top` is read as
//
//     var top = Enumerable.Range(0, items.Count).OrderByDescending(i => items[i].count).Take(2).ToList();
//     foreach (var tAt in top) { var t = items[tAt]; t.count++; }
//
// and what a name for a place is (Lowerer.Data.Changed.cs) does the rest. So is a list the elements are added to one by
// one (`hit.Add(item)`), and a `foreach` over such a chain with no local. One nothing changes is a list of copies, as it
// was. What can't be read so, and is changed, is refused (PCS0536, PickRefused).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;
using Microsoft.CodeAnalysis.Text;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages EachAsLoop(Reading reading) =>
            DataPass(reading, n => n is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ForEach" } } }, (planner, member, change) => planner.EachLoops(member, change));

        static SentMessages ListsAsPlaces(Reading reading) =>
            DataPass(reading, n => n is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax } || n is BaseObjectCreationExpressionSyntax, (planner, member, change) => planner.PickedLists(member, change));

        // A pass over the simulation's methods, each asked for its changes; of a game with data classes (`data`),
        // whose code changes one (`changed`).
        static SentMessages DataPass(Reading reading, Func<SyntaxNode, bool> candidate, Action<Lowerer, MethodDeclarationSyntax, Action<Rewrite>> plan, bool data = true, bool changed = true, bool either = false, Action<Lowerer, PropertyDeclarationSyntax, Action<Rewrite>> properties = null)
        {
            var (compilation, cancel) = (reading.Compilation, reading.Cancel);
            // (`data` false: what holds of a dictionary of lists too, of a list of lists, and of structs that have one. `either`: and of any game with data classes)
            static bool nested(TypeSyntax of) => of is GenericNameSyntax || of is ArrayTypeSyntax;
            var planner = reading.Planner();
            if (!data && !(either && planner.AnyData()) && !compilation.SyntaxTrees.Any(tree => !IsShownTree(tree) && (MayHave(tree, "Dictionary") || MayHave(tree, "List")) && tree.All<GenericNameSyntax>().Any(n => n.Identifier.ValueText == "Dictionary"
                    || n.Identifier.ValueText == "List" && nested(n.TypeArgumentList.Arguments.FirstOrDefault()) || n.Parent is ArrayTypeSyntax)
                || !IsShownTree(tree) && tree.All<ArrayTypeSyntax>().Any(array => array.RankSpecifiers.Count > 1)
                || MayHave(tree, "struct") && tree.All<StructDeclarationSyntax>().Any(made => made.Members.OfType<FieldDeclarationSyntax>().Any(f => nested(f.Declaration.Type)))))
                return null;
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            if (data && !planner.AnyData())
                return null;
            foreach (var tree in compilation.SyntaxTrees)
            {
                // The simulation's methods first: most files have none, and no line of theirs is looked at
                if (IsShownTree(tree) || reading.Simulated(tree).Count == 0 && properties == null || !tree.All().Any(candidate))
                    continue;
                planner.StudyData();
                if (data && changed && planner.dataChangedDirect.Count == 0)
                    return null;
                planner.model = planner.ModelOf(tree);
                bool linq = false;
                foreach (var member in reading.Simulated(tree).Where(d => d.DescendantNodes().Any(candidate)))
                    plan(planner, member, change);
                if (properties != null)
                    foreach (var property in tree.Declared<PropertyDeclarationSyntax>())
                        properties(planner, property, change);
                void change(Rewrite r)
                {
                    if (!linq && UsingLinq(tree, cancel) is Rewrite named)
                        Add(rewrites, tree, named);
                    linq = true;
                    Add(rewrites, tree, r);
                }
            }
            return Rewritten(compilation, rewrites, cancel);
        }

        // ---- `items.ForEach(i => i.count++);` ----

        // ...whose lambda changes the elements is the loop it is short for.
        void EachLoops(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            foreach (var s in member.Under<ExpressionStatementSyntax>())
            {
                if (!(s.Expression is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ForEach" } } } on } call) || LambdaOf(call) is not LambdaExpressionSyntax lambda
                    || ParameterOf(lambda, model) is not IParameterSymbol each || !IsChanged(each.Type) || !IsCollection(model.GetTypeInfo(on.Expression).Type, "List")
                    || lambda.DescendantNodes(n => !(n is AnonymousFunctionExpressionSyntax) || n == lambda).Any(n => n is ReturnStatementSyntax)
                    || s.Ancestors().Any(a => a is AnonymousFunctionExpressionSyntax)
                    || !DataEvents(lambda).Any(e => MayChange(e, ((INamedTypeSymbol)each.Type).OriginalDefinition)))
                    continue;
                bool block = lambda.Body is BlockSyntax;
                change(new Rewrite(TextSpan.FromBounds(s.SpanStart, on.Expression.SpanStart), "foreach (var " + each.Name + " in "));
                change(new Rewrite(TextSpan.FromBounds(on.Expression.Span.End, lambda.Body.SpanStart), block ? ") " : ") { "));
                change(new Rewrite(TextSpan.FromBounds(lambda.Body.Span.End, s.Span.End), block ? "" : "; }"));
            }
        }

        // ---- The lists ----

        sealed class Pick
        {
            public ExpressionSyntax Source;             // The stored list its elements are in, or the dictionary
            public string Key;                          // The type of a dictionary's keys: the places are those
            public string Number => Key ?? "int";
            public readonly List<Rewrite> Changes = new List<Rewrite>();
            public readonly HashSet<ISymbol> Lists = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            public readonly HashSet<SyntaxNode> Loops = new HashSet<SyntaxNode>();
            public readonly List<IdentifierNameSyntax> Uses = new List<IdentifierNameSyntax>();
            public bool Gathered;                       // Added to one by one, which nothing but this reads
            public SyntaxNode At;                       // What can't be read so
            public string Refused;

            public bool Refuse(SyntaxNode at, string text)
            {
                At ??= at;
                Refused ??= text;
                return false;
            }
        }

        // The numbers the loops of the method being read go by
        readonly Dictionary<SyntaxNode, string> pickNumbers = new Dictionary<SyntaxNode, string>();

        void PickedLists(MethodDeclarationSyntax member, Action<Rewrite> change)
        {
            var lists = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var loops = new HashSet<SyntaxNode>();
            void take(Pick pick)
            {
                lists.UnionWith(pick.Lists);
                loops.UnionWith(pick.Loops);
                foreach (var r in pick.Changes)
                    change(r);
            }
            foreach (var v in member.Under<VariableDeclaratorSyntax>())
                if (model.GetDeclaredSymbol(v) is ILocalSymbol local && !lists.Contains(local) && PickOf(local, v, loops) is Pick pick && pick.Refused == null && PickNeeded(pick, v, out _) && PickMoved(pick, v) == null)
                    take(pick);
            foreach (var loop in member.Under<ForEachStatementSyntax>())
                if (!loops.Contains(loop) && PickLoop(loop) is Pick pick && pick.Refused == null && PickMoved(pick, loop.Expression) == null)
                    take(pick);
        }

        // The data class a list or an array of one is of; null for anything else, and where nothing changes one.
        INamedTypeSymbol PickedOf(ITypeSymbol type)
        {
            var of = type is IArrayTypeSymbol { Rank: 1 } array ? array.ElementType : IsCollection(type, "List") ? ((INamedTypeSymbol)type).TypeArguments[0] : null;
            return of is INamedTypeSymbol data && IsChanged(data) ? data.OriginalDefinition : null;
        }

        // A local list that holds elements of a stored one, with what is read in its place. Null for any other local.
        Pick PickOf(ILocalSymbol local, VariableDeclaratorSyntax v, HashSet<SyntaxNode> done = null)
        {
            // (One whose list has given them up holds its own: IsTakenOut)
            if (v.Initializer == null || PickedOf(local.Type) == null || IsTakenOut(local) || !(v.Parent is VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax } declared))
                return null;
            var value = Strip(v.Initializer.Value);
            var pick = new Pick();
            if (done != null)
                pick.Loops.UnionWith(done);
            if (value is BaseObjectCreationExpressionSyntax made && (made.ArgumentList?.Arguments.Count ?? 0) == 0 && (made.Initializer?.Expressions.Count ?? 0) == 0 && !IsArray(v.Initializer.Value))
            {
                pick.Gathered = true;
                // The first element added says whose the list is
                foreach (var id in NamesOf(local, v))
                    if (id.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" } }, Parent: InvocationExpressionSyntax add } && add.ArgumentList.Arguments.Count == 1)
                    {
                        pick.Source ??= PlaceIn(add.ArgumentList.Arguments[0].Expression);
                        break;
                    }
                if (pick.Source == null || !PickSource(pick, pick.Source))
                    return null;
                pick.Changes.Add(new Rewrite(made.Span, "new List<" + pick.Number + ">()"));
            }
            else if (!PickChain(pick, value, out bool any))
            {
                return any ? pick : null;
            }
            if (!declared.Type.IsVar)
                pick.Changes.Add(new Rewrite(declared.Type.Span, "var"));
            PickUses(pick, local, v);
            return pick;
        }

        // `foreach (var t in items.OrderBy(...))` that changes its elements. One over a list or its `Where` is DataLoop's.
        Pick PickLoop(ForEachStatementSyntax loop)
        {
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsChanged(each.Type) || !(Strip(loop.Expression) is InvocationExpressionSyntax || Strip(loop.Expression) is BaseObjectCreationExpressionSyntax) || IsPlace(LoopedPlace(loop, model)))
                return null;
            var element = ((INamedTypeSymbol)each.Type).OriginalDefinition;
            if (!FoundIn(loop, each) && !DataEvents(loop.Statement).Any(e => MayChange(e, element)))
                return null;
            var pick = new Pick();
            if (!PickChain(pick, loop.Expression, out _))
                return null;
            PickEach(pick, loop, each);
            return pick;
        }

        // Whether a pick's elements may be changed while it is used: `definite` where a line of the method does, and not
        // only code it calls.
        bool PickNeeded(Pick pick, VariableDeclaratorSyntax v, out bool definite)
        {
            definite = false;
            var type = PickedOf(((ILocalSymbol)model.GetDeclaredSymbol(v)).Type);
            var member = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            bool may = pick.Gathered;
            foreach (var e in DataEvents(member))
            {
                if (!MayChange(e, type) || !e.Through.Any(pick.Lists.Contains) && !pick.Uses.Any(use => MayComeBefore(e.Node, v, use)))
                    continue;
                may = true;
                definite |= e.Of.Any(changed => WithinData(type, changed));
            }
            return may;
        }

        // The line that can move the elements while their places are kept, and what it says; null where none does.
        (SyntaxNode At, string Text)? PickMoved(Pick pick, SyntaxNode from) =>
            Unsteady("the list", $"can move the items of `{pick.Source}` this list was picked from. Finish using it before that line, or pick again after it.", pick.Uses, from, pick.Source, DataEvents(from.Ancestors().OfType<MemberDeclarationSyntax>().First()));

        // Whether a list can be the one places are kept of: one that is named the same wherever it is read.
        bool PickSource(Pick pick, ExpressionSyntax source)
        {
            source = Strip(source);
            if (source is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } values && MapOf(values.Expression) != null)
            {
                source = Strip(values.Expression);
                pick.Key = ((INamedTypeSymbol)model.GetTypeInfo(source).Type).TypeArguments[0].ToMinimalDisplayString(model, source.SpanStart);
            }
            else if (pick.Key != null && SamePlace(pick.Source, source))
            {
                return true;
            }
            if (!IsPlace(source) || !Calm(source) || !IsPlainIndex(source) || PickedOf(model.GetTypeInfo(source).Type) == null && MapOf(source) == null)
                return pick.Refuse(source, $"Store `{Brief(source)}` in a list of the class first, and pick from that.");
            if (pick.Source != null && !SamePlace(pick.Source, source))
                return pick.Refuse(source, $"This list holds items of both `{pick.Source}` and `{Brief(source)}`. Use a list for each.");
            pick.Source ??= source;
            return true;
        }

        static bool KeepsElements(string step) => step is "Where" or "OrderBy" or "OrderByDescending" or "ThenBy" or "ThenByDescending" or "Take" or "Skip" or "TakeWhile" or "SkipWhile" or "Reverse" or "DistinctBy" or "ToList" or "ToArray";

        // A chain that gives a stored list's own elements, over their places. `any`: it gives some list's elements,
        // whether or not it can be read so.
        bool PickChain(Pick pick, ExpressionSyntax e, out bool any)
        {
            any = true;
            e = Strip(e);
            if (e is BaseObjectCreationExpressionSyntax copy && copy.Initializer == null && copy.ArgumentList?.Arguments.Count == 1 && PickedOf(model.GetTypeInfo(copy).Type) != null
                && PickedOf(model.GetTypeInfo(copy.ArgumentList.Arguments[0].Expression).Type) != null)
            {
                var of = copy.ArgumentList.Arguments[0].Expression;
                pick.Changes.Add(new Rewrite(TextSpan.FromBounds(copy.SpanStart, of.SpanStart), ""));
                pick.Changes.Add(new Rewrite(TextSpan.FromBounds(of.Span.End, copy.Span.End), ".ToList()"));
                return Strip(of) is InvocationExpressionSyntax ? PickChain(pick, of, out _) : PickBase(pick, of);
            }
            if (!(e is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax on) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
            {
                any = e is QueryExpressionSyntax;
                return any && pick.Refuse(e, "Write the query as calls: `list.Where(x => ...).OrderBy(x => ...).ToList()`.");
            }
            bool list = IsCollection(method.ContainingType, "List"), linq = IsLinq(method) && method.ReducedFrom != null;
            any = linq || list;
            if (!any)
                return false;
            string step = method.Name;
            var under = Strip(on.Expression);
            if (list && step == "GetRange" && PickedOf(model.GetTypeInfo(under).Type) != null && !(under is InvocationExpressionSyntax))
            {
                if (IsPicked(pick, under))
                    return true;
                pick.Changes.Add(new Rewrite(TextSpan.FromBounds(call.SpanStart, call.ArgumentList.OpenParenToken.Span.End), "Enumerable.Range("));
                pick.Changes.Add(new Rewrite(new TextSpan(call.Span.End, 0), ".ToList()"));
                return PickSource(pick, under);
            }
            if (list && step == "FindAll")
            {
                pick.Changes.Add(new Rewrite(on.Name.Span, "Where"));
                pick.Changes.Add(new Rewrite(new TextSpan(call.Span.End, 0), ".ToList()"));
            }
            else if (!linq && step != "ToArray" || !KeepsElements(step))
            {
                // What makes new ones (`Select(x => new Item { ... })`) is no stored list's
                any = !(linq && step is "Select" or "SelectMany");
                return pick.Refuse(call, $"Use `Where`, `OrderBy`, `Take`, `Skip` and `Reverse` to pick them, or a loop that adds each to a list.");
            }
            bool stored = !(under is InvocationExpressionSyntax || under is BaseObjectCreationExpressionSyntax || under is QueryExpressionSyntax);
            if (step == "Reverse" && stored && !IsPicked(pick, under))
            {
                if (!PickSource(pick, under))
                    return false;
                if (pick.Key != null)
                    return pick.Refuse(call, "Sort the values by a field instead: a dictionary has no order to reverse.");
                string count = under + (IsArray(under) ? ".Length" : ".Count"), at = FreshPick(call, "at");
                pick.Changes.Add(new Rewrite(call.Span, "Enumerable.Range(0, " + count + ").Select(" + at + " => " + count + " - 1 - " + at + ")"));
                return true;
            }
            foreach (var argument in call.ArgumentList.Arguments)
                if (Strip(argument.Expression) is AnonymousFunctionExpressionSyntax lambda && !PickLambda(pick, lambda, under, 1))
                    return false;
            if (stored)
                return PickBase(pick, under);
            return PickChain(pick, under, out any);
        }

        bool IsPicked(Pick pick, ExpressionSyntax e) => Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && pick.Lists.Contains(local);

        // What a chain starts from: the list itself, as its places, or a list that is places already.
        bool PickBase(Pick pick, ExpressionSyntax from)
        {
            from = Strip(from);
            if (IsPicked(pick, from))
                return true;
            if (!PickSource(pick, from))
                return false;
            pick.Changes.Add(new Rewrite(from.Span).Write(pick.Key != null ? pick.Source + ".Keys" : "Enumerable.Range(0, " + from + (IsArray(from) ? ".Length" : ".Count") + ")", from.Span));
            return true;
        }

        // A lambda over the elements: over their places, each read where it is named. (Its source is known once the
        // chain's start is: the text is filled in then)
        bool PickLambda(Pick pick, AnonymousFunctionExpressionSyntax lambda, ExpressionSyntax under, int elements)
        {
            var parameters = lambda switch
            {
                SimpleLambdaExpressionSyntax one => new[] { one.Parameter },
                ParenthesizedLambdaExpressionSyntax many => many.ParameterList.Parameters.ToArray(),
                _ => Array.Empty<ParameterSyntax>(),
            };
            if (parameters.Length < elements)
                return pick.Refuse(lambda, "Use a lambda with one parameter: `item => ...`.");
            // (The chain goes down to its start: known there before any lambda is written)
            var source = pick.Source;
            for (var at = under; source == null;)
            {
                at = Strip(at);
                if (at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on })
                    at = on.Expression;
                else if (at is BaseObjectCreationExpressionSyntax { ArgumentList: { Arguments: { Count: 1 } } } copy)
                    at = copy.ArgumentList.Arguments[0].Expression;
                else if (PickSource(pick, at))
                    source = pick.Source;
                else
                    return false;
            }
            foreach (var p in parameters.Take(elements))
            {
                if (p.Type != null)
                    pick.Changes.Add(new Rewrite(p.Type.Span, pick.Number));
                var symbol = model.GetDeclaredSymbol(p);
                if (source.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == p.Identifier.ValueText))
                    return pick.Refuse(p, $"Give the lambda's `{p.Identifier}` another name: `{source}` uses it too.");
                foreach (var id in lambda.Body.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == p.Identifier.ValueText && Same(model.GetSymbolInfo(id).Symbol, symbol)))
                    pick.Changes.Add(new Rewrite(id.Span).Write(source + "[" + id + "]", id.Span));
            }
            return true;
        }

        // ---- What the code does with one ----

        void PickUses(Pick pick, ILocalSymbol local, VariableDeclaratorSyntax v)
        {
            pick.Lists.Add(local);
            foreach (var id in NamesOf(local, v))
            {
                pick.Uses.Add(id);
                if (!PickUse(pick, id))
                {
                    pick.Refuse(id, $"Only `{local.Name}[i]`, `foreach`, `{local.Name}.{(local.Type is IArrayTypeSymbol ? "Length" : "Count")}` and queries that give a value can be used on it here.");
                    return;
                }
            }
        }

        bool PickUse(Pick pick, IdentifierNameSyntax id)
        {
            ExpressionSyntax at = id;
            while (at.Parent is ParenthesizedExpressionSyntax around)
                at = around;
            string source = pick.Source.ToString();
            switch (at.Parent)
            {
                case ElementAccessExpressionSyntax element when element.Expression == at && element.ArgumentList.Arguments.Count == 1:
                {
                    // (One put in another's place, `top[0] = other`, is no change of the element)
                    if (element.Parent is AssignmentExpressionSyntax set && set.Left == element || element.Parent is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None))
                        return false;
                    pick.Changes.Add(new Rewrite(new TextSpan(element.SpanStart, 0), source + "["));
                    pick.Changes.Add(new Rewrite(new TextSpan(element.Span.End, 0), "]"));
                    return true;
                }
                case ForEachStatementSyntax loop when loop.Expression == at && model.GetDeclaredSymbol(loop) is ILocalSymbol each:
                    return PickEach(pick, loop, each);
                case MemberAccessExpressionSyntax read when read.Expression == at && !(read.Parent is InvocationExpressionSyntax):
                    return read.Name.Identifier.ValueText is "Count" or "Length";
                case MemberAccessExpressionSyntax on when on.Expression == at:
                    return PickCalled(pick, at);
                // Put in the place of the list they are of: the elements at those places
                case AssignmentExpressionSyntax set when set.Right == at && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && set.Parent is ExpressionStatementSyntax && pick.Key == null && SamePlace(set.Left, pick.Source):
                {
                    // (`kept.Add(item); kept.Add(item); items = kept;`: one object by two places of the list)
                    if (WithNames(() => HasTwice((ILocalSymbol)model.GetSymbolInfo(id).Symbol, pick.Source, set)))
                        return false;
                    string kept = FreshPick(id, "at");
                    pick.Changes.Add(new Rewrite(at.Span).Write(id + ".Select(" + kept + " => " + source + "[" + kept + "])." + (IsArray(pick.Source) ? "ToArray()" : "ToList()"), at.Span));
                    return true;
                }
                case ArgumentSyntax { Parent: { Parent: BaseObjectCreationExpressionSyntax copy } } when copy.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax next }:
                    return PickNext(pick, next);
            }
            return false;
        }

        // Another list picked from this one.
        bool PickNext(Pick pick, VariableDeclaratorSyntax v)
        {
            if (!(model.GetDeclaredSymbol(v) is ILocalSymbol local) || !(v.Parent is VariableDeclarationSyntax { Variables: { Count: 1 }, Parent: LocalDeclarationStatementSyntax } declared) || !PickChain(pick, v.Initializer.Value, out _))
                return false;
            if (!declared.Type.IsVar)
                pick.Changes.Add(new Rewrite(declared.Type.Span, "var"));
            PickUses(pick, local, v);
            return pick.Refused == null;
        }

        // `top.Count()`, `top.RemoveAt(0)`, `top.Where(t => ...).Sum(t => t.count)`.
        bool PickCalled(Pick pick, ExpressionSyntax at)
        {
            var start = at;
            for (; at.Parent is MemberAccessExpressionSyntax on && on.Expression == at && on.Parent is InvocationExpressionSyntax call; at = call)
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    return false;
                string name = method.Name;
                var arguments = call.ArgumentList.Arguments;
                if (KeepsElements(name) && (IsLinq(method) || name == "ToArray"))
                    continue;
                var lambda = arguments.Count == 1 ? Strip(arguments[0].Expression) as AnonymousFunctionExpressionSyntax : null;
                bool whole = at == start && IsCollection(method.ContainingType, "List");
                if (whole && name is "RemoveAt" or "RemoveRange" or "Clear" or "Reverse" or "GetRange" && name != "GetRange")
                    return true;
                if (whole && name == "Sort")
                    return lambda != null && PickLambda(pick, lambda, pick.Source, 2);
                if (whole && name == "RemoveAll")
                    return lambda != null && PickLambda(pick, lambda, pick.Source, 1);
                if (whole && name is "Add" or "Contains" or "Remove" or "IndexOf")
                    return arguments.Count == 1 && PickPlace(pick, arguments[0].Expression);
                if (whole && name is "FindAll" or "GetRange")
                    continue;
                if (whole && name is "Exists" or "TrueForAll" or "FindIndex" or "FindLastIndex" || IsLinq(method) && name is "Count" or "Any" or "All" or "Sum" or "Min" or "Max" or "Average" or "Select" or "SelectMany")
                {
                    if (arguments.Count == 0 && !(name is "Count" or "Any") || arguments.Count > 0 && lambda == null || DataIn(model.GetTypeInfo(call).Type).Any())
                        return false;
                    // (The steps before the end are the elements' own)
                    return (lambda == null || PickLambda(pick, lambda, pick.Source, 1)) && (at == start || PickSteps(pick, at, start));
                }
                return false;
            }
            // Elements still: gone through, or kept in another local
            if (at.Parent is ForEachStatementSyntax loop && loop.Expression == at && model.GetDeclaredSymbol(loop) is ILocalSymbol each)
                return PickSteps(pick, at, start) && PickEach(pick, loop, each);
            return at.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax next } && PickNext(pick, next)
                || at.Parent is ArgumentSyntax { Parent: { Parent: BaseObjectCreationExpressionSyntax { Parent: EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax copied } } } } && PickNext(pick, copied);
        }

        bool PickSteps(Pick pick, ExpressionSyntax at, ExpressionSyntax start) => PickChain(pick, at, out _);

        // A loop over places: each named as the loop's own local by its place.
        bool PickEach(Pick pick, ForEachStatementSyntax loop, ILocalSymbol each)
        {
            if (!pick.Loops.Add(loop))
                return true;
            string number = PickNumber(loop, each);
            pick.Lists.Add(each);
            pick.Uses.AddRange(loop.Statement.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == each.Name && Same(model.GetSymbolInfo(id).Symbol, each)));
            string named = loop.Type + " " + each.Name + " = " + pick.Source + "[" + number + "];";
            pick.Changes.Add(new Rewrite(loop.Type.Span, "var"));
            pick.Changes.Add(new Rewrite(loop.Identifier.Span).Write(number, loop.Identifier.Span));
            NameEach(loop, named, pick.Changes);
            return true;
        }

        string PickNumber(ForEachStatementSyntax loop, ILocalSymbol each) =>
            pickNumbers.TryGetValue(loop, out var number) ? number : pickNumbers[loop] = FreshPick(loop, each.Name + "At");

        string FreshPick(SyntaxNode at, string wanted) => FoundName(at, wanted);

        // The stored list an element is of, where it is named as one: `items[i]`, or a loop's own local over a list or a
        // chain of it.
        ExpressionSyntax PlaceIn(ExpressionSyntax e)
        {
            e = Strip(e);
            if (e is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1)
                return Strip(element.Expression);
            if (NamedElement(e) is ElementAccessExpressionSyntax named)
                return Strip(named.Expression);
            if (!(e is IdentifierNameSyntax id) || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol local) || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop))
                return null;
            var at = Strip(loop.Expression);
            while (at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } && KeepsElements(on.Name.Identifier.ValueText))
                at = Strip(on.Expression);
            return at;
        }

        // The element a local was declared with, `var item = items[i];`, where `i` is still what it was then.
        ElementAccessExpressionSyntax NamedElement(ExpressionSyntax e) =>
            Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && !Reassigned(local) && BoundTo(local) is ElementAccessExpressionSyntax element && element.ArgumentList.Arguments.Count == 1
                && (element.ArgumentList.Arguments[0].Expression is LiteralExpressionSyntax || element.ArgumentList.Arguments[0].Expression is IdentifierNameSyntax at && model.GetSymbolInfo(at).Symbol is ILocalSymbol number && PlaceStill(number)) ? element : null;

        // A number no line of the loop's body or the method changes: a `for`'s own is changed after the body.
        bool PlaceStill(ILocalSymbol number)
        {
            var declared = number.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            var within = declared?.Parent?.Parent is ForStatementSyntax counted ? counted.Statement : declared?.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() as SyntaxNode;
            return within != null && !Writes(within).Any(w => Same(model.GetSymbolInfo(Strip(w)).Symbol, number));
        }

        // An element named as one of the stored list's, as its place: `items[i]` as `i`, a loop's local as the number its
        // loop goes by.
        bool PickPlace(Pick pick, ExpressionSyntax e)
        {
            var value = Strip(e);
            if (value is ElementAccessExpressionSyntax element)
            {
                if (element.ArgumentList.Arguments.Count != 1 || !SamePlace(Strip(element.Expression), pick.Source) || !IsPlainIndex(element.ArgumentList.Arguments[0].Expression) || element.ArgumentList.Arguments[0].Expression.IsKind(SyntaxKind.IndexExpression))
                    return false;
                pick.Changes.Add(new Rewrite(TextSpan.FromBounds(e.SpanStart, element.ArgumentList.Arguments[0].SpanStart), ""));
                pick.Changes.Add(new Rewrite(TextSpan.FromBounds(element.ArgumentList.Arguments[0].Span.End, e.Span.End), ""));
                return true;
            }
            if (NamedElement(value) is ElementAccessExpressionSyntax named)
            {
                if (!SamePlace(Strip(named.Expression), pick.Source))
                    return false;
                pick.Changes.Add(new Rewrite(e.Span).Write(named.ArgumentList.Arguments[0].ToString(), e.Span));
                return true;
            }
            if (!(value is IdentifierNameSyntax id) || !(model.GetSymbolInfo(id).Symbol is ILocalSymbol local) || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop))
                return false;
            if (!pick.Loops.Contains(loop))
            {
                var over = Strip(loop.Expression);
                if (!(over is InvocationExpressionSyntax ? PickChain(pick, over, out _) : PickBase(pick, over)) || !PickEach(pick, loop, local))
                    return false;
            }
            else if (!SamePlace(PlaceIn(value), pick.Source) && !IsPicked(pick, loop.Expression))
                return false;
            pick.Changes.Add(new Rewrite(e.Span).Write(PickNumber(loop, local), e.Span));
            return true;
        }

        // ---- One that is changed, and can't be read so ----

        // A list of the elements of another that this lowering makes a list of copies: said where a line changes one of
        // them, which C# would change in the list they came from.
        void PickRefused(SyntaxNode body)
        {
            foreach (var v in body.Under<VariableDeclaratorSyntax>())
            {
                if (!(model.GetDeclaredSymbol(v) is ILocalSymbol local) || v.Initializer == null || !HoldsChanged(local.Type) || !IsShared(local.Type) || IsTakenOut(local) || !(Strip(v.Initializer.Value) is InvocationExpressionSyntax || Strip(v.Initializer.Value) is QueryExpressionSyntax || Strip(v.Initializer.Value) is BaseObjectCreationExpressionSyntax))
                    continue;
                var pick = PickOf(local, v);
                if (pick != null && !pick.Gathered && pick.Source != null)
                {
                    if (!PickNeeded(pick, v, out bool definite) || !definite)
                    {
                        // (A list of copies, then: by a method this calls, one can be out of date where it is read)
                        if ((pick.Refused != null || PickMoved(pick, v) != null) && PickStale(local, v) is (IdentifierNameSyntax read, DataEvent change))
                            RefuseAt(read, "PCS0536", $"`{local.Name}` holds copies of the `{DataIn(local.Type).First(IsChanged).Name}` objects of `{pick.Source}` in simulated code, and `{Brief(change.Node)}` can change them before this line. Make the list again after that call.");
                        continue;
                    }
                    if (pick.Refused == null && PickMoved(pick, v) is (SyntaxNode at, string text))
                        RefuseAt(at, "PCS0536", text);
                    else if (pick.Refused != null)
                        RefuseAt(pick.At, "PCS0536", $"`{local.Name}` holds the `{DataIn(local.Type).First(IsChanged).Name}` objects of `{pick.Source}`, and this method changes them. {pick.Refused}");
                    continue;
                }
                // Anything else .NET makes of them (a dictionary, a query's list), changed through the local
                if (IsMade(v.Initializer.Value) || pick != null && pick.Gathered || !(Strip(v.Initializer.Value) is InvocationExpressionSyntax || Strip(v.Initializer.Value) is QueryExpressionSyntax) || MakesNew(v.Initializer.Value))
                    continue;
                if (DataEvents(body).FirstOrDefault(e => e.Of.Count > 0 && e.Through.Contains(local, SymbolEqualityComparer.Default)) is DataEvent changed)
                    RefuseAt(changed.Node, "PCS0536", $"`{local.Name}` holds copies of the `{DataIn(local.Type).First(IsChanged).Name}` objects in simulated code, so this change would be lost. {pick?.Refused ?? "Keep their indexes in it, and change `list[index]`."}");
            }
            // `items.OrderBy(...).First().count++`
            foreach (var e in DataEvents(body))
            {
                // `Take().count++`, of a method of the game's own that gives one no list holds
                if (e.Of.Count > 0 && PickTarget(e.Node) is ExpressionSyntax on && Chain(on).Last() is InvocationExpressionSyntax asked && model.GetSymbolInfo(asked).Symbol is IMethodSymbol own
                    && own.DeclaringSyntaxReferences.Length > 0 && IsDataClass(own.ReturnType))
                {
                    RefuseAt(asked, "PCS0536", $"What `{own.Name}` returns can't be changed on this line. Store it in a local first: `{own.ReturnType.Name} given = {Brief(asked)};`");
                    continue;
                }
                if (e.Of.Count == 0 || !(e.Root is IMethodSymbol) || !(PickTarget(e.Node) is ExpressionSyntax target) || !(Chain(target).Last() is InvocationExpressionSyntax found) || IsMade(found)
                    || !(model.GetSymbolInfo(found).Symbol is IMethodSymbol from) || !IsLinq(from) && (from.ContainingType?.ContainingNamespace?.ToDisplayString() != "System.Collections.Generic" || from.Name is "Dequeue" or "Pop") || !(model.GetTypeInfo(found).Type is ITypeSymbol given) || !HoldsChanged(given) || MakesNew(found))
                    continue;
                RefuseAt(found, "PCS0536", from.Name == "GetValueOrDefault"
                    ? $"This would change a copy. Ask for it by its key: `if ({((found.Expression as MemberAccessExpressionSyntax)?.Expression.ToString() ?? "map")}.TryGetValue({found.ArgumentList.Arguments[0]}, out var found))`, and change `found`."
                    : IsDataClass(given)
                    ? $"This would change a copy. Store what you find in a local first: `{given.Name} found = {Brief(found)};`"
                    : $"This would change a copy. Store the list in a local first: `var found = {Brief(found)};`");
            }
        }

        // Where a list of copies is read after a call that changes what they are copies of.
        (IdentifierNameSyntax, DataEvent)? PickStale(ILocalSymbol local, VariableDeclaratorSyntax v)
        {
            var type = PickedOf(local.Type);
            var uses = NamesOf(local, v).Where(use => !Counted(use)).ToList();
            foreach (var e in DataEvents(v.Ancestors().OfType<MemberDeclarationSyntax>().First()))
                if (e.Calls != null && KnownOf(e) is DataEvent known && known.Of.Any(changed => WithinData(type, changed)) && uses.FirstOrDefault(use => MayComeBefore(e.Node, v, use)) is IdentifierNameSyntax read)
                    return (read, e);
            return null;
        }

        static ExpressionSyntax PickTarget(SyntaxNode node) => node switch
        {
            AssignmentExpressionSyntax a => a.Left,
            PrefixUnaryExpressionSyntax u => u.Operand,
            PostfixUnaryExpressionSyntax u => u.Operand,
            InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } => on.Expression,
            _ => null,
        };

        // A chain whose elements are its own: `lines.Select(l => new Item { ... }).ToList()`.
        bool MakesNew(ExpressionSyntax e)
        {
            for (e = Strip(e); e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call; e = Strip(on.Expression))
                if (on.Name.Identifier.ValueText is "Select" or "SelectMany" or "ConvertAll" or "ToDictionary" && call.ArgumentList.Arguments.LastOrDefault()?.Expression is LambdaExpressionSyntax { ExpressionBody: ExpressionSyntax made } && IsMade(made))
                    return true;
            return e is QueryExpressionSyntax { Body: { SelectOrGroup: SelectClauseSyntax { Expression: ExpressionSyntax selected } } } && IsMade(selected);
        }
    }
}
