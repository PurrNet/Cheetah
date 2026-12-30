// What a value made anew still shares. `new List<Bag>(bags)`, `bags.Where(...).ToList()` and what a method of the game's
// hands back are lists of their own in C#, but the list in each of their bags is the very one in `bags`: only an outer
// list was made. The simulation copies it all, so once code changes one of them, C# shows it in both and the simulation
// in one. HeldFrom says which places a value has something of, and SharedLink refuses the two where code can tell
// (PCS0401 for structs that hold a list, PCS0402 for lists), as Lowerer.Collections.Shared.cs does for a place stored as it is.
//
// Not refused: a copy nothing changes after, one of values only (`List<int>`), a list put back in its own place
// (`bags = bags.Where(...).ToList();`), and one whose old place is emptied before anything changes (`bags.Clear();`).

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
        // What a value has that a place has too: what is `Depth` elements into the value is, in C#, what is `Level` elements
        // into `Of`, by `Place`. (`new List<Bag>(bags)`: one element in, one element into `bags`.)
        sealed class HeldLink
        {
            public ExpressionSyntax Place;
            public ISymbol Of, Root;
            public int Level, Depth;
            // The call of a method of the game's that hands it back, where the place is in that method
            public ExpressionSyntax By;

            public HeldLink At(int depth, int level) => new HeldLink { Place = Place, Of = Of, Root = Root, By = By, Depth = depth, Level = level };

            // What is at least `depth` elements into the value: a new list's elements, not the list
            public HeldLink Deep(int depth) => Depth >= depth ? this : At(depth, Level + depth - Depth);

            // An element of the value
            public HeldLink Element() => Depth > 0 ? At(Depth - 1, Level) : At(0, Level + 1);
        }

        readonly HashSet<SyntaxNode> heldAsked = new HashSet<SyntaxNode>(); // The locals and methods HeldFrom is in the middle of

        // The places a value has something of. `to`: where the value is used, by which a place may have let go of it.
        List<HeldLink> HeldFrom(ExpressionSyntax value, SyntaxNode to = null)
        {
            var links = new List<HeldLink>();
            value = Strip(value);
            to ??= value;
            switch (value)
            {
                case null:
                    return links;
                case CastExpressionSyntax cast:
                    return HeldFrom(cast.Expression, to);
                case AwaitExpressionSyntax awaited:
                    return HeldFrom(awaited.Expression, to);
                case ConditionalExpressionSyntax either:
                    return HeldFrom(either.WhenTrue, to).Concat(HeldFrom(either.WhenFalse, to)).ToList();
                case BinaryExpressionSyntax two when two.IsKind(SyntaxKind.CoalesceExpression):
                    return HeldFrom(two.Left, to).Concat(HeldFrom(two.Right, to)).ToList();
                case SwitchExpressionSyntax picks:
                    return picks.Arms.SelectMany(arm => HeldFrom(arm.Expression, to)).ToList();
                case BaseObjectCreationExpressionSyntax made:
                    if (made.ArgumentList?.Arguments.Count > 0 && IsShared(model.GetTypeInfo(made).Type) && ElementOf(model.GetTypeInfo(made.ArgumentList.Arguments[0].Expression).Type) != null)
                        links.AddRange(HeldFrom(made.ArgumentList.Arguments[0].Expression, to).Select(link => link.Deep(1)));
                    return links;
                case QueryExpressionSyntax query:
                    return query.Body.SelectOrGroup is SelectClauseSyntax { Expression: IdentifierNameSyntax row } && row.Identifier.ValueText == query.FromClause.Identifier.ValueText && query.Body.Continuation == null
                        ? HeldFrom(query.FromClause.Expression, to).Select(link => link.Deep(1)).ToList() : links;
                case InvocationExpressionSyntax call:
                    return HeldByCall(call, to);
                // A map's values, and a pair's: the map's elements
                case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } values when IsCollection(model.GetTypeInfo(values.Expression).Type, "Dictionary"):
                    return HeldFrom(values.Expression, to).Select(link => link.Deep(1)).ToList();
                case MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Value" } } } pair when IsPair(model.GetTypeInfo(pair.Expression).Type):
                    return HeldFrom(pair.Expression, to);
            }
            if (!IsPlace(value))
                return links;
            // `Rows()[0]`, `bags.Where(...).ToList()[0].items`
            if (Chain(value).Last() is InvocationExpressionSyntax start)
            {
                links = HeldFrom(start, to);
                foreach (var part in Chain(value).Reverse().Skip(1))
                    links = part is ElementAccessExpressionSyntax ? links.Select(link => link.Element()).ToList()
                        : links.Count > 0 && model.GetSymbolInfo(part).Symbol is ISymbol field ? new List<HeldLink> { new HeldLink { Place = value, Of = field, Root = field, By = links[0].By } } : new List<HeldLink>();
                return links;
            }
            var (of, level) = KeptAt(value);
            if (of == null)
                return links;
            links.Add(new HeldLink { Place = value, Of = of, Level = level, Root = model.GetSymbolInfo(ChainThrough(value).Last()).Symbol });
            if (!(of is ILocalSymbol || of is IParameterSymbol) || !(of.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode declared) || declared.SyntaxTree != value.SyntaxTree || !heldAsked.Add(declared))
                return links;
            // ...and what its local was given
            foreach (var link in of is ILocalSymbol local ? HeldByLocal(local, declared, to) : HeldByLambda(declared))
            {
                var at = link;
                for (int i = 0; i < level; i++)
                    at = at.Element();
                links.Add(at);
            }
            heldAsked.Remove(declared);
            return links;
        }

        static bool IsPair(ITypeSymbol type) => type is INamedTypeSymbol { Name: "KeyValuePair" } pair && NamespaceEquals(pair.ContainingNamespace, "System.Collections.Generic");

        // What a local holds: an element of what a loop goes through, or what it was given and what was put in it.
        IEnumerable<HeldLink> HeldByLocal(ILocalSymbol local, SyntaxNode declared, SyntaxNode to)
        {
            if (declared is ForEachStatementSyntax loop)
                return HeldFrom(loop.Expression).Select(link => link.Element());
            // (A name for a place is read as the place: ChainThrough)
            if (NamesPlace(local) != null && !Reassigned(local) || !(declared.Ancestors().OfType<MemberDeclarationSyntax>().FirstOrDefault() is SyntaxNode body))
                return Enumerable.Empty<HeldLink>();
            var links = new List<HeldLink>();
            if (declared is VariableDeclaratorSyntax { Initializer: { } first })
                links.AddRange(HeldFrom(first.Value).Where(link => !LetGo(body, declared, to, link)));
            foreach (var set in body.Under<AssignmentExpressionSyntax>())
                if (set.IsKind(SyntaxKind.SimpleAssignmentExpression) && !set.Span.Contains(to.Span) && Strip(set.Left) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local))
                    links.AddRange(HeldFrom(set.Right).Where(link => !Same(link.Of, local) && !LetGo(body, set, to, link)));
            if (IsShared(local.Type))
                foreach (var (value, store, _, at, least) in StoredOnce(body))
                    if (Same(at.Of, local) && !store.Span.Contains(to.Span) && !(store is VariableDeclaratorSyntax) && !(store is AssignmentExpressionSyntax whole && Strip(whole.Left) is IdentifierNameSyntax))
                        links.AddRange(HeldFrom(value).Where(link => !Same(link.Of, local) && !LetGo(body, store, to, link)).Select(link => link.Deep(least)).Select(link => link.At(at.Level + link.Depth, link.Level)));
            return links.Where(link => link.Depth >= 0);
        }

        // A lambda's parameter: an element of what its chain goes through
        IEnumerable<HeldLink> HeldByLambda(SyntaxNode declared)
        {
            var lambda = declared.FirstAncestorOrSelf<LambdaExpressionSyntax>();
            return lambda != null && declared.Parent is LambdaExpressionSyntax or ParameterListSyntax { Parameters: { Count: 1 }, Parent: LambdaExpressionSyntax }
                    && lambda.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } } }
                ? HeldFrom(on.Expression).Select(link => link.Element()) : Enumerable.Empty<HeldLink>();
        }

        // Whether a place had let go of it by the time the local was used: `var bag = bags[i]; bags.RemoveAt(i); other.Add(bag);`
        bool LetGo(SyntaxNode body, SyntaxNode given, SyntaxNode used, HeldLink link) =>
            link.By == null && body.DescendantNodes().Where(node => node is AssignmentExpressionSyntax || node is InvocationExpressionSyntax).Any(node => node.SpanStart >= given.Span.End && node.Span.End <= used.SpanStart && Takes(node, link));

        // What a call hands back: an element or the elements of what a chain goes through, or what a method of the game's
        // returns.
        List<HeldLink> HeldByCall(InvocationExpressionSyntax call, SyntaxNode to)
        {
            var links = new List<HeldLink>();
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return links;
            if (method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method))
                return HeldByMethod(call, method);
            if (!(call.Expression is MemberAccessExpressionSyntax on))
                return links;
            var element = ElementOf(model.GetTypeInfo(on.Expression).Type);
            if (element == null)
                return links;
            var arguments = call.ArgumentList.Arguments;
            var of = HeldFrom(on.Expression, to);
            switch (method.Name)
            {
                // (Taken out: the place has it no more)
                case "Dequeue": case "Pop":
                    return links;
                case "Select":
                    return LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: { } each } ? Lasting(HeldFrom(each)).Select(link => link.At(link.Depth + 1, link.Level)).ToList() : links;
                case "SelectMany":
                    return LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: { } many } ? Lasting(HeldFrom(many)).Select(link => link.Deep(1)).ToList() : links;
                case "ToDictionary":
                    return arguments.Count == 1 ? of.Select(link => link.Deep(1)).ToList()
                        : arguments[1].Expression is LambdaExpressionSyntax { ExpressionBody: { } kept } ? Lasting(HeldFrom(kept)).Select(link => link.At(link.Depth + 1, link.Level)).ToList() : links;
                case "GroupBy": case "Chunk":
                    return of.Select(link => link.Deep(1)).Select(link => link.At(link.Depth + 1, link.Level)).ToList();
                case "Clone":
                    return of.Select(link => link.Deep(1)).ToList();
            }
            var given = method.ReturnType;
            if (SymbolEqualityComparer.Default.Equals(given, element) || IsPair(element) && SymbolEqualityComparer.Default.Equals(given, ((INamedTypeSymbol)element).TypeArguments[1]))
                return of.Select(link => link.Element()).ToList();
            if (!SymbolEqualityComparer.Default.Equals(ElementOf(given), element))
                return links;
            links.AddRange(of.Select(link => link.Deep(1)));
            foreach (var argument in arguments)
            {
                var type = model.GetTypeInfo(argument.Expression).Type;
                if (SymbolEqualityComparer.Default.Equals(ElementOf(type), element))
                    links.AddRange(HeldFrom(argument.Expression, to).Select(link => link.Deep(1)));
                else if (SymbolEqualityComparer.Default.Equals(type, element))
                    links.AddRange(HeldFrom(argument.Expression, to).Select(link => link.At(link.Depth + 1, link.Level)));
            }
            return links;
        }

        // What is left of a value's places outside the lambda or the method it was worked out in: its own locals and
        // parameters are gone, and a field reached by one of them (`bag.items`) is that field of any.
        IEnumerable<HeldLink> Lasting(IReadOnlyList<HeldLink> links)
        {
            foreach (var link in links)
                if (!(link.Root is ILocalSymbol || link.Root is IParameterSymbol))
                    yield return link;
                // (One of a value made there is nobody else's)
                else if (!Same(link.Of, link.Root) && (link.Root is IParameterSymbol || HeldFrom(ChainThrough(link.Place).Last()).Count > 1))
                    yield return new HeldLink { Place = link.Place, Of = link.Of, Root = link.Of, Level = link.Level, Depth = link.Depth, By = link.By };
        }

        List<HeldLink> HeldByMethod(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var declared = (method.ReducedFrom ?? method).OriginalDefinition;
            var links = new List<HeldLink>();
            if (!(declared.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is MethodDeclarationSyntax syntax) || !heldAsked.Add(syntax))
                return links;
            List<HeldLink> found = new List<HeldLink>(), lasting;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                var given = syntax.ExpressionBody != null ? new[] { syntax.ExpressionBody.Expression } : syntax.Under<ReturnStatementSyntax>().Select(r => r.Expression).Where(e => e != null);
                foreach (var value in given.ToList())
                    found.AddRange(HeldFrom(value));
                lasting = Lasting(found).ToList();
            }
            finally
            {
                model = saved;
                heldAsked.Remove(syntax);
            }
            links.AddRange(lasting.Select(link => new HeldLink { Place = link.Place, Of = link.Of, Root = link.Root, Level = link.Level, Depth = link.Depth, By = call }));
            // What it was handed, handed back
            foreach (var link in found)
                if (link.Of is IParameterSymbol parameter && HandedTo(call, method, parameter) is ExpressionSyntax handed)
                    foreach (var from in HeldFrom(handed))
                        links.Add(from.Depth <= link.Level ? from.At(link.Depth, from.Level + link.Level - from.Depth) : from.At(link.Depth + from.Depth - link.Level, from.Level));
            return links;
        }

        ExpressionSyntax HandedTo(InvocationExpressionSyntax call, IMethodSymbol method, IParameterSymbol parameter)
        {
            if (method.ReducedFrom is IMethodSymbol extended && Same(extended.OriginalDefinition.Parameters[0], parameter))
                return (call.Expression as MemberAccessExpressionSyntax)?.Expression;
            return call.ArgumentList.Arguments.FirstOrDefault(a => a.RefKindKeyword.IsKind(SyntaxKind.None) && ParameterOf(a, method)?.Name == parameter.Name)?.Expression;
        }

        // What is `depth` elements into a type
        static ITypeSymbol Within(ITypeSymbol type, int depth)
        {
            for (; depth > 0 && type != null; depth--)
                type = IsCollection(type, "Dictionary") ? ((INamedTypeSymbol)type).TypeArguments[1] : ElementOf(type) is ITypeSymbol element && IsPair(element) ? ((INamedTypeSymbol)element).TypeArguments[1] : ElementOf(type);
            return type;
        }

        // ---- Refused where code can tell the two apart ----

        // A value stored that has something of another place's: true where that was refused.
        bool SharedLink(SyntaxNode body, ExpressionSyntax value, SyntaxNode store, ExpressionSyntax into, (ISymbol Of, int Level) at, HeldLink link)
        {
            var type = Within(model.GetTypeInfo(value).Type, link.Depth);
            if (type == null || !Shares(type) || AnyData() && HoldsChanged(type) || Same(at.Of, link.Root) && at.Of is ILocalSymbol)
                return false;
            // `var row = Row();` of a list the method keeps is ChangedCopies' to say
            if (store is VariableDeclaratorSyntax && link.By != null && link.Depth == 0 && HandsBack(value) != null)
                return false;
            // ...and `var pick = n > 2 ? xs : ys;` is ChosenCollection's
            if (at.Of is ILocalSymbol && link.Depth == 0 && IsShared(type) && ChosenPlaces(Strip(value)).Any())
                return false;
            int level = at.Level + link.Depth;
            // `bags = bags.Where(...).ToList();`: back in its own place
            if (store is AssignmentExpressionSyntax set && Same(at.Of, link.Of) && level == link.Level
                && (link.By == null ? SamePlace(set.Left, link.Place) : IsWholePlace(set.Left) && Same(link.Root, link.Of) && link.By is InvocationExpressionSyntax { Expression: IdentifierNameSyntax }))
                return false;
            if (TakenOut(store, link, at.Of))
                return false;
            bool own = link.Root is ILocalSymbol || link.Root is IParameterSymbol { RefKind: RefKind.None };
            var told = at.Of is ILocalSymbol local ? ToldInLocal(body, store, link, own, local, level)
                : own ? ToldApart(body, store, (link.Of, link.Level), link.Root, (at.Of, level))
                : ReachAnywhere(link.Of) >= link.Level || at.Of != null && ReachAnywhere(at.Of) >= level ? store : null;
            if (told == null)
                return false;

            string goes = into != null ? $"`{into}`" : at.Of != null ? $"`{at.Of.Name}`" : "it";
            string place = $"`{link.Place}`" + (link.By != null ? $" (by `{Short(link.By)}`)" : "");
            int line = told.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
            string after = told == store ? "code changes one later" : told is AwaitExpressionSyntax ? $"what runs while line {line} waits can change one" : $"line {line} (`{Short(told)}`) changes one";
            bool list = IsShared(type);
            string code = list ? "PCS0402" : "PCS0401";
            string its = list ? "" : " with its own " + string.Join(" and ", ((INamedTypeSymbol)type).GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic && Shares(f.Type)).Select(f => "`" + f.Name + "`"));
            string what = list ? CollectionKind(type) : "`" + type.Name + "`";
            string both = $"{goes} would have a copy of {(link.Depth > 0 ? link.Level > 0 ? "each " + what + " in " : "each " : link.Level > 0 && !(link.Place is ElementAccessExpressionSyntax) ? "one " + what + " in " : list ? "the " + what + " " : "")}{place}{its}, and {after}. In C# both would change. ";
            if (at.Of is ILocalSymbol && told != store && ChangesOf(told, link))
                RefuseAt(value, code, both + $"Make {goes} after that line, or use {place} itself.");
            else
                RefuseAt(value, code, both + CopiedWhole(value, store, into, link, type));
            return true;
        }

        // Whether the line that tells is a change of the place, not of the copy
        bool ChangesOf(SyntaxNode told, HeldLink link) =>
            told is AwaitExpressionSyntax || told is InvocationExpressionSyntax call && CollectionChangedIn(call, link.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default))
            || told.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => Same(model.GetSymbolInfo(id).Symbol, link.Of));

        // What to write in place of it: each copied with its lists, or the one kept in one place.
        string CopiedWhole(ExpressionSyntax value, SyntaxNode store, ExpressionSyntax into, HeldLink link, ITypeSymbol type)
        {
            string one = link.Depth > 0 ? "one" : value.ToString();
            string copy = CopyWhole(type, one);
            if (link.Depth == 0)
                return copy == null || !IsShared(type) && !(Strip(value) is IdentifierNameSyntax) ? "Copy the list yourself, or keep one and its index."
                    : IsShared(type) ? $"Store a copy: `{copy}`." : $"Give the copy lists of its own: `{copy}`, or keep one and its index.";
            var goal = into == null ? null : model.GetTypeInfo(into).Type;
            // What is gone through: `bags.Where(b => b.n > 5)` of that and a `ToList()`, `bags` of `new List<Bag>(bags)`
            var through = Strip(value);
            if (through is BaseObjectCreationExpressionSyntax { ArgumentList: { Arguments: { Count: 1 } made } })
                through = Strip(made[0].Expression);
            else if (through is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToList" or "ToArray" } } } listed })
                through = Strip(listed.Expression);
            bool set = store is AssignmentExpressionSyntax;
            if (copy != null && link.Depth == 1 && IsCollection(goal, "List") && !IsCollection(model.GetTypeInfo(through).Type, "Dictionary") && !(through is ConditionalExpressionSyntax)
                && !(set && through.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(name => Same(model.GetSymbolInfo(name).Symbol, KeptAt(into).Of))))
                return $"Keep them in one list and their indexes in the other (`List<int>`), or give each copy its own lists: `{(set ? into + ".Clear(); " : "")}foreach (var one in {through}) {into}.Add({copy});`";
            return "Keep them in one place and their indexes or keys in the other" + (copy != null ? $", or give each copy its own lists: `{copy}`." : ", or give each copy its own lists.");
        }

        // `new Bag { n = bag.n, items = new List<int>(bag.items) }`: null where it has more in it than a line shows
        static string CopyWhole(ITypeSymbol type, string of)
        {
            if (IsShared(type))
                return Shares(Within(type, 1)) ? null : CopyOf(type, of);
            var fields = type.GetMembers().OfType<IFieldSymbol>().Where(f => !f.IsStatic).ToList();
            if (fields.Count > 4 || fields.Any(f => f.IsReadOnly || f.AssociatedSymbol != null || f.DeclaredAccessibility == Accessibility.Private || Shares(f.Type) && (!IsShared(f.Type) || Shares(Within(f.Type, 1)))))
                return null;
            return "new " + type.Name + " { " + string.Join(", ", fields.Select(f => f.Name + " = " + (IsShared(f.Type) ? CopyOf(f.Type, of + "." + f.Name) : of + "." + f.Name))) + " }";
        }

        // Whether the place gives up what was stored before a line changes it: `kept.AddRange(bags); bags.Clear();`
        bool TakenOut(SyntaxNode store, HeldLink link, ISymbol into)
        {
            if (link.By != null)
                return false;
            for (SyntaxNode line = store.FirstAncestorOrSelf<StatementSyntax>(); line?.Parent is SyntaxNode around && !(line is MemberDeclarationSyntax) && !(line is AnonymousFunctionExpressionSyntax); line = around)
            {
                if (!(around is BlockSyntax block))
                    continue;
                foreach (var next in block.Statements.Where(s => s.SpanStart >= line.Span.End))
                {
                    if (next is ExpressionStatementSyntax taking && (Takes(taking.Expression, link) || Apart(store, taking.Expression, link)))
                        return true;
                    if (next is LocalDeclarationStatementSyntax { Declaration: { Variables: { Count: 1 } names } } && names[0].Initializer != null && Takes(names[0].Initializer.Value, link))
                        return true;
                    if (next is ReturnStatementSyntax || next.DescendantNodesAndSelf().OfType<AwaitExpressionSyntax>().Any()
                        || ChangedPlaces(next).Any(change => ReachOf(change.Place, change.Set, link.Of) >= link.Level || into != null && ReachOf(change.Place, change.Set, into) >= 0 && !(change.Node is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Add" or "AddRange" } } } }))
                        || next.Under<InvocationExpressionSyntax>().Any(call => CollectionChangedIn(call, link.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)) || into is IFieldSymbol && CollectionChangedIn(call, into, new HashSet<ISymbol>(SymbolEqualityComparer.Default))))
                        return false;
                }
            }
            return false;
        }

        // The collection an element is in: `bags` of `bags[i]`; the place itself where that isn't an element.
        static ExpressionSyntax Holder(HeldLink link) =>
            link.Level > 0 && Strip(link.Place) is ElementAccessExpressionSyntax element ? element.Expression : link.Place;

        // `bags = new List<Bag>();`, `bags.Clear();`, and of one element `bags.RemoveAt(i);`, `bags[i] = other;`
        bool Takes(SyntaxNode node, HeldLink link)
        {
            var holder = Holder(link);
            if (node is AssignmentExpressionSyntax set && set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return SamePlace(set.Left, holder) && !set.Right.DescendantNodesAndSelf().OfType<SimpleNameSyntax>().Any(name => Same(model.GetSymbolInfo(name).Symbol, link.Of))
                    || link.Depth == 0 && link.Level > 0 && Strip(set.Left) is ElementAccessExpressionSyntax slot && SamePlace(slot, link.Place);
            if (!(node is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on }) || link.Level == 0 || !SamePlace(on.Expression, holder))
                return false;
            return on.Name.Identifier.ValueText == "Clear" || link.Depth == 0 && on.Name.Identifier.ValueText is "RemoveAt" or "Remove" or "RemoveAll" or "Dequeue" or "Pop";
        }

        // `far = bags.Where(b => b.n > 5).ToList();` with `bags.RemoveAll(b => b.n > 5);` or `bags = bags.Where(b => !(b.n > 5)).ToList();`
        // after: each is in one of the two.
        bool Apart(SyntaxNode store, ExpressionSyntax next, HeldLink link)
        {
            if (link.Depth != 1 || !(KeptBy(store, link) is LambdaExpressionSyntax { ExpressionBody: { } kept } first))
                return false;
            if (next is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "RemoveAll" } } } on } call && SamePlace(on.Expression, link.Place))
                return LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: { } gone } && SameTest(kept, first, gone, LambdaOf(call), false);
            return next is AssignmentExpressionSyntax set && SamePlace(set.Left, link.Place) && KeptBy(set, link) is LambdaExpressionSyntax { ExpressionBody: { } left } second && SameTest(kept, first, left, second, true);
        }

        LambdaExpressionSyntax KeptBy(SyntaxNode store, HeldLink link) =>
            store.DescendantNodes().OfType<InvocationExpressionSyntax>().Where(call => call.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Where" or "FindAll" } } } on && SamePlace(on.Expression, link.Place)).Select(LambdaOf).FirstOrDefault();

        // Whether two tests of one parameter are the same, or each the other's opposite
        static bool SameTest(ExpressionSyntax a, LambdaExpressionSyntax of, ExpressionSyntax b, LambdaExpressionSyntax by, bool opposite)
        {
            string named(LambdaExpressionSyntax lambda) => lambda.DescendantNodes().OfType<ParameterSyntax>().First().Identifier.ValueText;
            string text(ExpressionSyntax e, string name) => string.Concat(e.DescendantTokens().Select(token => token.ValueText == name ? "_" : token.Text));
            a = Strip(a);
            b = Strip(b);
            string first = text(a, named(of)), second = text(b, named(by));
            if (!opposite)
                return first == second;
            string not(ExpressionSyntax e, string name) =>
                e is PrefixUnaryExpressionSyntax u && u.IsKind(SyntaxKind.LogicalNotExpression) ? text(Strip(u.Operand), name)
                : e is BinaryExpressionSyntax two && Opposite(two.Kind()) is string sign ? text(two.Left, name) + sign + text(two.Right, name) : null;
            return not(a, named(of)) == second || not(b, named(by)) == first;
        }

        static string Opposite(SyntaxKind kind) => kind switch
        {
            SyntaxKind.EqualsExpression => "!=",
            SyntaxKind.NotEqualsExpression => "==",
            SyntaxKind.LessThanExpression => ">=",
            SyntaxKind.GreaterThanOrEqualExpression => "<",
            SyntaxKind.GreaterThanExpression => "<=",
            SyntaxKind.LessThanOrEqualExpression => ">",
            _ => null,
        };

        // The line that tells what a local holds from the place it is of: one that changes the place, with what the local
        // holds read after it, or one that changes what the local holds. Null for none.
        SyntaxNode ToldInLocal(SyntaxNode body, SyntaxNode store, HeldLink link, bool own, ILocalSymbol local, int level)
        {
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            var root = own ? link.Root : null;
            var changes = ChangedPlaces(body).Where(change => !store.Span.Contains(change.Node.Span) && !change.Node.Span.Contains(store.Span)).ToList();
            var of = changes.Where(change => ReachOf(change.Place, change.Set, link.Of, root) >= link.Level).Select(change => change.Node);
            if (!own && ReachAnywhere(link.Of) >= link.Level)
                of = of.Concat(body.Under<InvocationExpressionSyntax>().Where(call => !store.Span.Contains(call.Span) && !call.Span.Contains(store.Span) && model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } }
                    && CollectionChangedIn(call, link.Of, new HashSet<ISymbol>(SymbolEqualityComparer.Default)))).Concat(body.Under<AwaitExpressionSyntax>());
            List<SyntaxNode> reads = null;
            foreach (var change in of)
                if (RunsAfter(change, store, declared) && (reads ??= DeepReads(body, local, level)).Any(read => RunsAfter(read, change, declared)))
                    return change;
            foreach (var (node, place, set) in changes)
                if (RunsAfter(node, store, declared) && ReachOf(place, set, local) >= level
                    && (own ? body.Under<IdentifierNameSyntax>().Any(read => Same(model.GetSymbolInfo(read).Symbol, link.Root) && RunsAfter(read, node, null)) : !GivenAnother(body, node, link)))
                    return node;
            return null;
        }

        // Whether the place is given another list after the change, before anything else reads it: `bags = kept;`
        bool GivenAnother(SyntaxNode body, SyntaxNode change, HeldLink link)
        {
            var given = body.DescendantNodes().Where(node => node is AssignmentExpressionSyntax || node is InvocationExpressionSyntax).FirstOrDefault(node => node.SpanStart > change.Span.End && Takes(node, link));
            return given != null && given.FirstAncestorOrSelf<StatementSyntax>()?.Parent is BlockSyntax block && block.Span.Contains(change.Span)
                && !body.Under<IdentifierNameSyntax>().Any(id => id.SpanStart > change.Span.End && id.Span.End <= given.SpanStart && Same(model.GetSymbolInfo(id).Symbol, link.Of));
        }

        // Where code reads what is `level` elements into a local, or a list in it: not its length, nor a number of an element's.
        List<SyntaxNode> DeepReads(SyntaxNode body, ISymbol named, int level, int guard = 0) =>
            body.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == named.Name && Same(model.GetSymbolInfo(id).Symbol, named) && ReadsDeep(body, id, level, guard)).ToList<SyntaxNode>();

        bool ReadsDeep(SyntaxNode body, ExpressionSyntax at, int level, int guard)
        {
            if (guard > 6)
                return true;
            for (int depth = 0; ;)
            {
                bool there = depth >= level;
                var type = model.GetTypeInfo(at).Type;
                switch (at.Parent)
                {
                    case ParenthesizedExpressionSyntax inside:
                        at = inside;
                        continue;
                    case MemberAccessExpressionSyntax member when member.Expression == at && member.Parent is InvocationExpressionSyntax call && call.Expression == member:
                        if (there)
                            return true;
                        // A chain's lambdas are each given an element, and it may hand elements on
                        if (call.ArgumentList.Arguments.Select(a => a.Expression).OfType<LambdaExpressionSyntax>().Any(lambda => ParameterOf(lambda, model) is IParameterSymbol each && DeepReads(lambda, each, level - depth - 1, guard + 1).Count > 0))
                            return true;
                        var given = model.GetTypeInfo(call).Type;
                        if (given == null || !Shares(Within(given, 0)) && !Shares(Within(given, 1)))
                            return false;
                        if (!SymbolEqualityComparer.Default.Equals(ElementOf(given), ElementOf(type)) || IsShared(ElementOf(type)) && level - depth == 1)
                            return true;
                        at = call;
                        continue;
                    case MemberAccessExpressionSyntax member when member.Expression == at:
                        if (IsShared(type))
                        {
                            if (there || member.Name.Identifier.ValueText != "Values")
                                return there;
                        }
                        else if (!(model.GetTypeInfo(member).Type is ITypeSymbol part) || !Shares(part))
                            return false;
                        at = member;
                        continue;
                    case ElementAccessExpressionSyntax element when element.Expression == at:
                        if (there)
                            return true;
                        depth++;
                        at = element;
                        continue;
                    case ForEachStatementSyntax loop when loop.Expression == at:
                        return there || !(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || DeepReads(loop.Statement, each, level - depth - 1, guard + 1).Count > 0;
                    case AssignmentExpressionSyntax set when set.Left == at:
                        return false;
                    case EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax v } when model.GetDeclaredSymbol(v) is ILocalSymbol other:
                        return Shares(other.Type) && DeepReads(body, other, Math.Max(level - depth, 0), guard + 1).Count > 0;
                    default:
                        return type != null && (Shares(type) || Shares(Within(type, 1)));
                }
            }
        }
    }
}
