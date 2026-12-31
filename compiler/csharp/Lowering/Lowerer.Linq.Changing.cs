// A query's lambda that changes something (`foes.Where(foe => foe.Hit(5)).ToList()`). The query is one loop here, which
// runs each lambda once for each element that comes to it. .NET does the same with only some queries: it runs no lambda at
// all where it can count without (`Select(...).Any()`), leaves out those of the elements nothing reads (`Skip`, `Last`),
// and runs them all before the first item for a sort or a `Reverse`, each differently in one version and another. So a
// lambda that changes something is only taken in the queries below, where every version runs what the loop does, and said
// to be one a query can't have in any other.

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
        // The steps that hand one element on before they ask for the next. All of a query's have to be of these
        static readonly HashSet<string> StepsInTurn = new HashSet<string>(StringComparer.Ordinal)
            { "Where", "Select", "Let", "AsEnumerable", "Take", "TakeWhile", "SkipWhile" };

        // The ends that ask for every element, or for each until one is what they look for
        static readonly HashSet<string> EndsInTurn = new HashSet<string>(StringComparer.Ordinal)
            { "ToList", "ToArray", "ToHashSet", "ToDictionary", "Count", "LongCount", "Sum", "Average", "Min", "Max", "MinBy", "MaxBy", "Aggregate", "All", "Any", "First", "FirstOrDefault", "Contains" };

        // Whether what `step` works out for each element, `body`, only works a value out, or may change something there: said
        // where it may not. `what`: the step, as the message names it.
        bool ChangesAllowed(SyntaxNode step, SyntaxNode body, string what, string instead = "Use a loop: `foreach (var item in ...) { ... }`")
        {
            if (body == null || ChainQuiet(body, lambdas: true) && !ChangesHanded(body))
                return true;
            bool lambda = body.Parent is LambdaExpressionSyntax;
            // (The loop's own item, handed to code that changes it: `foes.Where(foe => Hit(foe))`)
            var each = StepParameter(step);
            bool item = Writes(body.Parent).Any(target => Same(model.GetSymbolInfo(Root(target)).Symbol, each) && (IsHanded(target) || IsDataClass(ItemType(each) as INamedTypeSymbol)))
                || body.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(call => call.Expression is MemberAccessExpressionSyntax { Expression: { } on } && Same(model.GetSymbolInfo(Root(on)).Symbol, each)
                    && IsDataClass(ItemType(each) as INamedTypeSymbol) && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, on));
            if (!item && InTurnWhole(step))
            {
                // (These of a list's own read each item once, as the loop does)
                bool items = step is InvocationExpressionSyntax own && model.GetSymbolInfo(own).Symbol is IMethodSymbol method && !IsLinq(method) && method.Name is "Exists" or "TrueForAll" or "ConvertAll" or "FindIndex" or "FindLastIndex";
                // (A sort has every item before it works the first key out)
                if (IsOrder(StepName(step, model)) || GoneThrough(step).FirstOrDefault(source => MayGiveAnother(body, source, items)) is not ExpressionSyntax gone)
                    return true;
                RefuseAt(lambda ? body.Parent : body, "PCS0550", $"{(lambda ? "The lambda in " : "")}{what} can change the {CollectionKind(model.GetTypeInfo(gone).Type)} it goes through. {CopyFirst(step, gone) ?? (StepName(step, model) is "RemoveAll" or "RemoveWhere" ? $"Change it before or after {what}." : instead)}");
                return false;
            }
            string said = lambda && step is InvocationExpressionSyntax sort ? ShuffleRefused(sort, StepName(sort, model), (LambdaExpressionSyntax)body.Parent) : null;
            RefuseAt(lambda ? body.Parent : body, "PCS0550", said ?? $"{(lambda ? "The lambda in " : "")}{what} changes something, which a query can't do in simulated code. {instead}");
            return false;
        }

        // How to let `step` go through a copy of `gone` (of a dictionary's keys: its entries can't be kept): null where that isn't what it reads its items from, or it takes them away
        string CopyFirst(SyntaxNode step, ExpressionSyntax gone)
        {
            var read = gone.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Keys" or "Values" } } } part && part.Expression == gone ? part : gone;
            return StepName(step, model) is "RemoveAll" or "RemoveWhere" || GoneThrough(step).First() != gone ? null
                : $"Go through a copy: `{Short(read)}.{(model.GetTypeInfo(read).Type is IArrayTypeSymbol ? "ToArray" : IsCollection(model.GetTypeInfo(read).Type, "Dictionary") ? "Keys.ToList" : "ToList")}()`.";
        }

        static ITypeSymbol ItemType(ISymbol item) => (item as IParameterSymbol)?.Type ?? (item as ILocalSymbol)?.Type;

        // Whether `body` hands a list or an object to code of the game's that changes it: `foes.Where(foe => Add(found, foe))`,
        // or `bags.Where(bag => bag.Take())` where that is the object's own.
        bool ChangesHanded(SyntaxNode body) =>
            body.DescendantNodesAndSelf().Any(n => (n is ArgumentSyntax argument ? argument.Expression : n is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax } on ? on.Expression : null) is ExpressionSyntax handed
                && model.GetTypeInfo(handed).Type is ITypeSymbol type && (IsShared(type) || IsDataClass(type as INamedTypeSymbol))
                && n.FirstAncestorOrSelf<InvocationExpressionSyntax>() is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } })
            && ChangesOutside(body);

        bool ClauseAllowed(SyntaxNode clause, ExpressionSyntax body) => ChangesAllowed(clause, body, $"The query's `{ClauseWord(clause)}`");

        // Whether the query `step` is part of is one of those, from its source to its end.
        bool InTurnWhole(SyntaxNode step)
        {
            // A list's own searches, `RemoveAll` and the like go through its elements themselves
            if (step is InvocationExpressionSyntax own && model.GetSymbolInfo(own).Symbol is IMethodSymbol method && !IsLinq(method))
                return true;
            var whole = step as ExpressionSyntax ?? step.FirstAncestorOrSelf<QueryExpressionSyntax>();
            InvocationExpressionSyntax end = null;
            while (whole != null && end == null)
            {
                while (whole.Parent is ParenthesizedExpressionSyntax around)
                    whole = around;
                if (whole.Parent is MemberAccessExpressionSyntax on && on.Expression == whole && on.Parent is InvocationExpressionSyntax next && model.GetSymbolInfo(next).Symbol is IMethodSymbol linq && IsLinq(linq))
                {
                    whole = next;
                    end = ChainSteps.Contains(linq.Name) ? null : next;
                }
                // `from foe in foes.Where(...)`: that one's elements are the query's own
                else if (whole.Parent is FromClauseSyntax { Parent: QueryExpressionSyntax query } from && from.Expression == whole)
                    whole = query;
                else
                    break;
            }
            // (A step that is the query's end is its own)
            if (end == null && step is InvocationExpressionSyntax last && !ChainSteps.Contains(StepName(last, model)))
                whole = end = last;
            if (!(ChainOf(whole, model) is LinqChain chain) || chain.Steps.Count == 0 && chain.End == null)
                return false;
            // A sort that ends the query takes every element, then works each one's key out, in turn: `OrderBy(foe => Random.value)`
            if (chain.Steps.Count > 0 && IsOrder(StepName(chain.Steps[chain.Steps.Count - 1], model)))
                return chain.Steps.Take(chain.Steps.Count - 1).All(s => StepsInTurn.Contains(StepName(s, model)))
                    && (chain.End == null ? whole.Parent is CommonForEachStatementSyntax sorted && sorted.Expression == whole : StepName(chain.End, model) is "ToList" or "ToArray");
            if (!chain.Steps.All(s => StepsInTurn.Contains(StepName(s, model))))
                return false;
            if (chain.End == null)
                return whole.Parent is CommonForEachStatementSyntax each && each.Expression == whole || whole.Parent is ArgumentSyntax { Parent: { Parent: SyntaxNode taken } }
                    && model.GetSymbolInfo(taken).Symbol is IMethodSymbol taker && IsCollection(taker.ContainingType, "List") && taker.Name == "AddRange";
            string name = StepName(chain.End, model);
            bool tested = LambdaOf(chain.End) != null;
            var given = model.GetTypeInfo(chain.End).Type;
            return EndsInTurn.Contains(name)
                // .NET asks a `Select` how many it has, where nothing tests its items
                && !(name == "Any" && !tested && !(chain.Steps.Count > 0 && StepName(chain.Steps[chain.Steps.Count - 1], model) == "Where"))
                // (...and stops at the first NaN for the least)
                && !(name == "Min" && (IsNullable(given) ? ((INamedTypeSymbol)given).TypeArguments[0] : given)?.SpecialType is SpecialType.System_Single or SpecialType.System_Double);
        }

        // ---- A lambda that changes the list its query goes through ----

        // .NET goes on over the list it began with where a lambda gives the place another, and throws in one version and not in
        // another where it adds to that list or takes from it. The loop reads the place each time round.

        // The lists that the query or the list's own method `step` is part of goes through, or puts what it finds in.
        IEnumerable<ExpressionSyntax> GoneThrough(SyntaxNode step)
        {
            var whole = step as ExpressionSyntax ?? step.FirstAncestorOrSelf<QueryExpressionSyntax>();
            yield return BeginsWith(whole is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } ? on.Expression : whole, through: false);
            foreach (var into in whole.Ancestors().TakeWhile(a => !(a is StatementSyntax || a is LambdaExpressionSyntax)).OfType<InvocationExpressionSyntax>())
                if (into.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "AddRange" } } } adds && !adds.Span.Contains(whole.Span) && IsCollection(model.GetTypeInfo(adds.Expression).Type, "List"))
                    yield return Strip(adds.Expression);
        }

        // What a query goes through first: `foes` of `foes.Where(...).Select(...)` and of `from foe in foes`, `byId` of `byId.Values`.
        // `through`: `foes` of `foes.ToList().Select(...)` too, and not the list made of it.
        ExpressionSyntax BeginsWith(ExpressionSyntax e, bool through = true)
        {
            while (true)
            {
                e = Strip(e);
                if (e is QueryExpressionSyntax query)
                    e = query.FromClause.Expression;
                else if (through && e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "ToArray" } } } own, ArgumentList: { Arguments: { Count: 0 } } } copy && IsShared((model.GetSymbolInfo(copy).Symbol as IMethodSymbol)?.ContainingType))
                    e = own.Expression;
                else if (e is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax on } call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { ReducedFrom: { } } method && IsLinq(method) && (through || !IsShared(method.ReturnType)))
                    e = on.Expression;
                else if (e is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Keys" or "Values" } } } part && model.GetSymbolInfo(part).Symbol is IPropertySymbol view && IsCollection(view.ContainingType, "Dictionary"))
                    e = part.Expression;
                else
                    return e;
            }
        }

        // Whether `body`, or the game's own code it calls, may give `source` another list, or change how many that has. One list
        // can have two names, so what is changed is asked by its type, where it isn't surely another.
        // `items`: it may set the list's items, as it may an array's.
        bool MayGiveAnother(SyntaxNode body, ExpressionSyntax source, bool items)
        {
            bool place = IsPlace(source) || model.GetSymbolInfo(source).Symbol is IPropertySymbol; // (`Foes => foes` is read as `foes`)
            if (!place && (source is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax || source is InvocationExpressionSyntax made && model.GetSymbolInfo(made).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } }))
                return false; // (Made for the query: `foes.ToList().Select(...)`)
            var type = model.GetTypeInfo(source).Type;
            var named = model.GetSymbolInfo(source).Symbol;
            var steps = Chain(source).Skip(1).ToList(); // (`rows` and `row` of `rows[i].spots` and `row.spots`)
            var owned = HasItsOwn(named, model);
            return MayRun(body, model, (at, m) =>
            {
                int change = ChangeAt(at, m);
                if (change == 0)
                    return false;
                var changed = m.GetSymbolInfo(at).Symbol;
                if (change == AnotherGiven && steps.Any(step => Same(model.GetSymbolInfo(step).Symbol, changed)))
                    return true;
                var one = m.GetTypeInfo(at).Type;
                if (change != AnotherGiven && IsShared(one) && steps.Any(step => MayBeOne(model.GetTypeInfo(step).Type, one)))
                    return true;
                if (!MayBeOne(type, one) || (items || type is IArrayTypeSymbol) && change == ItemSet || !place && change == AnotherGiven)
                    return false;
                if (Same(changed, named))
                    return true;
                // (A method's parameter is a name for what it is handed, and asked of where that is)
                if (changed is IParameterSymbol { ContainingSymbol: IMethodSymbol owner } && AskedWhereHanded(owner, body))
                    return false;
                if (changed is null or IParameterSymbol)
                    return true;
                if (owned || HasItsOwn(changed, m) || change == AnotherGiven && changed is ILocalSymbol)
                    return false;
                // Two fields have two lists where the simulation keeps each its own
                return !(HasPlace(changed) && HasPlace(named) && (change == AnotherGiven || !SayCopies));
            }, new HashSet<ISymbol>(SymbolEqualityComparer.Default));
        }

        // Whether what `method` does to a parameter is found where it is called in `body` (ChangeAt): by no name that may be
        // another's, and it isn't the one `body` is in.
        bool AskedWhereHanded(IMethodSymbol method, SyntaxNode body) =>
            method.MethodKind is MethodKind.Ordinary or MethodKind.LocalFunction or MethodKind.Constructor && !method.IsVirtual && !method.IsAbstract && !method.IsOverride && method.ContainingType.TypeKind != TypeKind.Interface
            && ChangingBody(method) is SyntaxNode syntax && !(syntax.SyntaxTree == body.SyntaxTree && syntax.Span.Contains(body.Span));

        // ...or, of a `foreach` over a property, only the first
        bool GivesAnother(SyntaxNode code, ExpressionSyntax source) => MayRun(code, model, (at, m) => ChangeAt(at, m) == AnotherGiven && !(m.GetSymbolInfo(at).Symbol is ILocalSymbol) && MayBeOne(m.GetTypeInfo(at).Type, model.GetTypeInfo(source).Type), new HashSet<ISymbol>(SymbolEqualityComparer.Default));

        static bool HasPlace(ISymbol s) => s is IFieldSymbol || s is IPropertySymbol property && IsAutoProperty(property);

        // Whether a list of type `a` can be one of type `b`: `IReadOnlyList<int>` is a name for a `List<int>`.
        static bool MayBeOne(ITypeSymbol a, ITypeSymbol b) =>
            a != null && b != null && a.IsReferenceType && b.IsReferenceType && a.SpecialType != SpecialType.System_String && b.SpecialType != SpecialType.System_String && (Same(a, b) || IsKindOf(a, b) || IsKindOf(b, a));

        static bool IsKindOf(ITypeSymbol a, ITypeSymbol b)
        {
            if (b.TypeKind == TypeKind.Interface)
                return a.AllInterfaces.Any(i => Same(i, b));
            for (var up = a.BaseType; up != null; up = up.BaseType)
                if (Same(up, b))
                    return up.SpecialType != SpecialType.System_Object;
            return false;
        }

        // Whether a local or a field has a list nothing else has: every one it is given is made there, and none is given on.
        bool HasItsOwn(ISymbol s, CachedModel m)
        {
            if (s is ILocalSymbol local)
                return local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: { } made } } declared && declared.SyntaxTree == m.SyntaxTree && MadeHere(made, m)
                    && declared.FirstAncestorOrSelf<MemberDeclarationSyntax>().Under<IdentifierNameSyntax>().Where(use => use.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(use).Symbol, local))
                        .All(use => use.Parent is ReturnStatementSyntax || OnlyWorkedWith(use, m, handed: !SayCopies));
            // (Where two names are two lists, two fields are told apart without this)
            if (!SayCopies || !(s is IFieldSymbol field) || !IsShared(field.Type) || field.DeclaringSyntaxReferences.Length == 0)
                return false;
            field = field.OriginalDefinition;
            if (ownFields.TryGetValue(field, out bool known))
                return known;
            return ownFields[field] = field.DeclaringSyntaxReferences.All(part => !(part.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: { } first } }) || first is InitializerExpressionSyntax || MadeHere(first, ModelOf(part.SyntaxTree)))
                && GameTrees().All(tree => tree.GetRoot().Under<IdentifierNameSyntax>().Where(use => use.Identifier.ValueText == field.Name).All(use =>
                {
                    var its = ModelOf(tree);
                    if (!Same(its.GetSymbolInfo(use).Symbol?.OriginalDefinition, field))
                        return true;
                    var whole = use.Parent is MemberAccessExpressionSyntax of && of.Name == use ? of : (ExpressionSyntax)use;
                    return whole.Parent is AssignmentExpressionSyntax set && set.Left == whole ? MadeHere(set.Right, its) : OnlyWorkedWith(whole, its);
                }));
        }

        readonly Dictionary<ISymbol, bool> ownFields = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // Whether `e` makes the list it gives: `new List<int>()`, `foes.ToList()`.
        bool MadeHere(ExpressionSyntax e, CachedModel m) => Strip(e) is BaseObjectCreationExpressionSyntax or ArrayCreationExpressionSyntax or ImplicitArrayCreationExpressionSyntax
            || Strip(e) is InvocationExpressionSyntax gives && m.GetSymbolInfo(gives).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } method && (IsLinq(method) || IsShared(method.ContainingType));

        // Whether the list `at` names is only read, changed or gone through there, or by the method of the game's it is handed
        // to, and gets no other name. `handed`: a method's parameter is none.
        bool OnlyWorkedWith(ExpressionSyntax at, CachedModel m, bool handed = false, HashSet<ISymbol> seen = null)
        {
            if (at.Parent is MemberAccessExpressionSyntax on && on.Expression == at || at.Parent is ElementAccessExpressionSyntax || at.Parent is CommonForEachStatementSyntax)
                return true;
            if (!(at.Parent is ArgumentSyntax argument) || !argument.RefKindKeyword.IsKind(SyntaxKind.None))
                return false;
            if (handed)
                return true;
            if (!(argument.Parent?.Parent is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.LocalFunction or MethodKind.ReducedExtension } method)
                || method.IsVirtual || method.IsAbstract || method.IsOverride || method.ContainingType.TypeKind == TypeKind.Interface)
                return false;
            if (!(TakenBy(argument, m) is IParameterSymbol { IsParams: false } taken) || !(taken.ContainingSymbol is IMethodSymbol owner && ChangingBody(owner) is SyntaxNode body))
                return false;
            seen ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            return !seen.Add(taken) || UsesOf(taken, body).All(use => OnlyWorkedWith(use, ModelOf(body.SyntaxTree), false, seen));
        }

        // The parameter `argument` is for, as it is declared
        IParameterSymbol TakenBy(ArgumentSyntax argument, CachedModel m)
        {
            var saved = model;
            model = m;
            try
            {
                return ParameterOf(argument)?.OriginalDefinition;
            }
            finally
            {
                model = saved;
            }
        }

        IEnumerable<IdentifierNameSyntax> UsesOf(IParameterSymbol parameter, SyntaxNode body) =>
            body.Under<IdentifierNameSyntax>().Where(use => use.Identifier.ValueText == parameter.Name && Same(ModelOf(body.SyntaxTree).GetSymbolInfo(use).Symbol?.OriginalDefinition, parameter));

        // How a list is changed where `at` names it: it is given another, it grows or loses some, or an item of it is set.
        const int AnotherGiven = 3, SizeChanged = 2, ItemSet = 1;

        int ChangeAt(ExpressionSyntax at, CachedModel m)
        {
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is PostfixUnaryExpressionSyntax sure && sure.IsKind(SyntaxKind.SuppressNullableWarningExpression))
                at = (ExpressionSyntax)at.Parent;
            if (IsSet(at))
                return AnotherGiven;
            switch (at.Parent)
            {
                case ElementAccessExpressionSyntax item when item.Expression == at:
                {
                    ExpressionSyntax whole = item;
                    while (whole.Parent is ParenthesizedExpressionSyntax around)
                        whole = around;
                    return IsSet(whole) ? ItemSet : 0;
                }
                case MemberAccessExpressionSyntax on when on.Expression == at && on.Parent is InvocationExpressionSyntax call && call.Expression == on:
                    return m.GetSymbolInfo(call).Symbol is IMethodSymbol method && (Changes(method, at, m) || method.ReducedFrom is IMethodSymbol extended && CollectionParameterChanged(extended.Parameters[0])) ? m.GetTypeInfo(at).Type is IArrayTypeSymbol ? ItemSet : SizeChanged : 0;
                case ConditionalAccessExpressionSyntax maybe when maybe.Expression == at:
                    return maybe.WhenNotNull is InvocationExpressionSyntax { Expression: MemberBindingExpressionSyntax } called && m.GetSymbolInfo(called).Symbol is IMethodSymbol run && Changes(run, at, m) ? SizeChanged
                        : maybe.WhenNotNull is ElementBindingExpressionSyntax bound && IsSet(bound) ? ItemSet : 0;
                case ArgumentSyntax handed when CollectionArgumentChanged(handed) || DataArgumentChanged(handed):
                    return m.GetTypeInfo(at).Type is IArrayTypeSymbol || OnlySetsItems(handed, m, new HashSet<ISymbol>(SymbolEqualityComparer.Default)) ? ItemSet : SizeChanged;
                // (Handed to the engine's own code, which may fill it: `GetComponents(found)`)
                case ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax takes } } when IsShared(m.GetTypeInfo(at).Type):
                    return m.GetSymbolInfo(takes).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } library && !QuietLibrary(library) && !IsShared(library.ContainingType)
                        && library.ContainingType.SpecialType == SpecialType.None && library.ContainingNamespace?.ToDisplayString() != "System" ? SizeChanged : 0;
            }
            return 0;
        }

        // Whether the method `argument` is handed to sets items of that list and does no more to it.
        bool OnlySetsItems(ArgumentSyntax argument, CachedModel m, HashSet<ISymbol> seen)
        {
            if (!OnlyWorkedWith(argument.Expression, m) || !(TakenBy(argument, m) is IParameterSymbol taken) || !(ChangingBody((IMethodSymbol)taken.ContainingSymbol) is SyntaxNode body))
                return false;
            var its = ModelOf(body.SyntaxTree);
            return !seen.Add(taken) || UsesOf(taken, body).All(use => use.Parent is ArgumentSyntax on && (CollectionArgumentChanged(on) || DataArgumentChanged(on)) ? OnlySetsItems(on, its, seen) : ChangeAt(use, its) <= ItemSet);
        }

        // Whether a place is given a value: `at = ...`, `at++`, `(at, other) = ...`, `Fill(ref at)`.
        static bool IsSet(ExpressionSyntax at) => at.Parent switch
        {
            AssignmentExpressionSyntax set => set.Left == at,
            PostfixUnaryExpressionSyntax _ => true,
            PrefixUnaryExpressionSyntax up => up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression),
            ArgumentSyntax argument => argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || argument.RefKindKeyword.IsKind(SyntaxKind.OutKeyword) || argument.Parent is TupleExpressionSyntax parts && IsSet(parts),
            _ => false,
        };

        // Whether `found` is so of something `code` works out, or the game's own code it calls: each override of a method, and
        // what each class makes of an interface's. A delegate may be any code.
        bool MayRun(SyntaxNode code, CachedModel m, Func<ExpressionSyntax, CachedModel, bool> found, HashSet<ISymbol> seen)
        {
            foreach (var node in code.DescendantNodesAndSelf().OfType<ExpressionSyntax>())
            {
                if (found(node, m))
                    return true;
                var called = m.GetSymbolInfo(node).Symbol;
                if (called is IMethodSymbol { MethodKind: MethodKind.DelegateInvoke })
                    return true;
                if (!(called is IMethodSymbol || called is IPropertySymbol))
                    continue;
                called = ((called as IMethodSymbol)?.ReducedFrom ?? called).OriginalDefinition;
                foreach (var one in called is IMethodSymbol method ? OverridesOf(method).Concat(IsSimulatedInterface(method.ContainingType) ? Implementations(method) : Enumerable.Empty<IMethodSymbol>()).Prepend(called)
                    : PropertyOverrides((IPropertySymbol)called).Concat(IsSimulatedInterface(called.ContainingType) ? InterfaceProperties((IPropertySymbol)called) : Enumerable.Empty<IPropertySymbol>()).Prepend(called))
                    if (seen.Add(one) && one.DeclaringSyntaxReferences.Any(part => MayRun(part.GetSyntax(), ModelOf(part.SyntaxTree), found, seen)))
                        return true;
            }
            return false;
        }

        // ---- A sort whose comparison changes something ----

        // .NET compares as often as its version's sort does, so a comparison that changes something outside it gives another
        // answer in each: said here, at its own line. (What only it knows of, a local of its own, it may change)
        bool ComparisonAllowed(SyntaxNode body, string name)
        {
            if (!ChangesOutside(body))
                return true;
            RefuseAt(body, "PCS0550", $"The comparison in `{name}` changes something, which a sort can't do in simulated code. Change it before or after the sort.");
            return false;
        }

        // Whether `body`, or the game's own code it calls, changes what is known outside it.
        bool ChangesOutside(SyntaxNode body) => MayRun(body, model, (at, m) => ChangeAt(at, m) is int change && change != 0 && Outside(at, change, m, body), new HashSet<ISymbol>(SymbolEqualityComparer.Default));

        // Whether what `at` names is known outside the method or the lambda it is in.
        bool Outside(ExpressionSyntax at, int change, CachedModel m, SyntaxNode body)
        {
            var name = Root(at);
            var root = m.GetSymbolInfo(name).Symbol;
            // (`row.hp = 3` changes the row, and `rows.Add(row)` the list, by whatever name)
            bool named = change == AnotherGiven && at == name;
            if (root is IParameterSymbol parameter)
                return named ? parameter.RefKind != RefKind.None
                    : parameter.Type.IsReferenceType && !((IsShared(parameter.Type) || IsDataClass(parameter.Type as INamedTypeSymbol)) && parameter.ContainingSymbol is IMethodSymbol owner && AskedWhereHanded(owner, body));
            if (!(root is ILocalSymbol local))
                return true;
            if (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode declared && !(at.Ancestors().FirstOrDefault(a => a is LambdaExpressionSyntax or LocalFunctionStatementSyntax or MemberDeclarationSyntax)?.Span.Contains(declared.Span) ?? false))
                return true;
            return !named && !HasItsOwn(local, m) && InObject(at, change, m);
        }

        // Whether what is changed is an object's, and not a part of the value a local has: `at` of `at.x = 3` for a vector.
        static bool InObject(ExpressionSyntax at, int change, CachedModel m)
        {
            for (var e = change == AnotherGiven ? Inner(at) : at; e != null; e = Inner(e))
                if (m.GetTypeInfo(e).Type is { IsReferenceType: true })
                    return true;
            return false;

            static ExpressionSyntax Inner(ExpressionSyntax e) => e switch { MemberAccessExpressionSyntax part => part.Expression, ElementAccessExpressionSyntax item => item.Expression, ParenthesizedExpressionSyntax around => around.Expression, _ => null };
        }

        // `foes.ToList()` is read as `foes`, but where one of `codes`, which run as it is gone through, changes that.
        bool CopyReadAs(ExpressionSyntax source, IEnumerable<SyntaxNode> codes)
        {
            source = Strip(source);
            if (!(source is InvocationExpressionSyntax) || dataTaken.ContainsKey(source) || !IsShared(model.GetTypeInfo(source).Type))
                return false;
            var of = BeginsWith(source);
            return of != source && (IsPlace(of) || model.GetSymbolInfo(of).Symbol is IPropertySymbol) && codes.Any(code => code != null && !Calm(code) && ChangesSource(code, of));
        }

        // Whether an index in `e` may be another number once one of `codes` has run: `n` of `rows[n]`.
        bool IndexMoves(ExpressionSyntax e, IEnumerable<SyntaxNode> codes)
        {
            var counts = new HashSet<ISymbol>(e.DescendantNodesAndSelf().OfType<BracketedArgumentListSyntax>().SelectMany(l => l.DescendantNodes()).OfType<IdentifierNameSyntax>()
                .Select(n => model.GetSymbolInfo(n).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);
            return counts.Count > 0 && codes.Any(code => code != null && !Calm(code) && MayRead(code, (at, m) => counts.Contains(m.GetSymbolInfo(at).Symbol) && Changed(at, m), model));
        }

        // ---- A `Reverse` in a loop that changes what it goes through ----

        // .NET's `Reverse` takes every item before it gives the last one. The loop goes through the source from its end, which
        // is the same but where the loop's body changes what is still to come.

        // Whether `body`, or the game's own code it calls, changes a collection of `source`'s type: that one, or another name of it.
        bool ChangesSource(SyntaxNode body, ExpressionSyntax source)
        {
            var type = model.GetTypeInfo(source).Type;
            return type != null && MayRead(body, (at, m) => MayBeOne(m.GetTypeInfo(at).Type, type) && Changed(at, m), model);
        }

        // Whether `at` is written where it stands: given a value, or one of its own, or changed by a call.
        bool Changed(ExpressionSyntax at, CachedModel m)
        {
            while (at.Parent is ParenthesizedExpressionSyntax || at.Parent is ElementAccessExpressionSyntax place && place.Expression == at || at.Parent is MemberAccessExpressionSyntax part && part.Expression == at)
            {
                at = (ExpressionSyntax)at.Parent;
                if (at.Parent is InvocationExpressionSyntax call && call.Expression == at)
                    return !(m.GetSymbolInfo(call).Symbol is IMethodSymbol method) || Changes(method, ((MemberAccessExpressionSyntax)at).Expression, m);
            }
            return at.Parent is AssignmentExpressionSyntax set && set.Left == at || at.Parent is PostfixUnaryExpressionSyntax || at.Parent is ArgumentSyntax argument && (!argument.RefKindKeyword.IsKind(SyntaxKind.None)
                    || !(m.GetSymbolInfo(argument.Parent.Parent).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } }))
                || at.Parent is PrefixUnaryExpressionSyntax up && (up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression));
        }

        // The steps before a `Reverse` in the `foreach` over `chain`, where its body changes what they read: a list of what they
        // give comes first, as .NET's `Reverse` has it, and the loop goes over that. 0 where the loop can be one. (Entities a
        // query finds are read by their row, which a list doesn't have; an object of the game's in a list is that list's own)
        int StepsFirst(LinqChain chain, SyntaxNode body)
        {
            int back = chain.End == null && chain.Made == null && chain.Source != null ? chain.Steps.FindIndex(step => StepName(step, model) == "Reverse") : -1;
            if (back <= 0 || chain.Steps.Skip(back).Any(step => step is LetClauseSyntax) || code != null && FoundSource(chain.Source, model, out _, out _) != null || !ChangesRead(body, chain.Steps.Take(back)))
                return 0;
            var given = ElementAfter(Parted(chain, back).Head);
            return given != null && (SayCopies || !IsDataClass(given as INamedTypeSymbol)) ? back : 0;
        }

        // Whether `body`, or what it calls, changes a field or a local that `steps` read for each item, or a list they may read
        // by another name.
        bool ChangesRead(SyntaxNode body, IEnumerable<SyntaxNode> steps)
        {
            var changed = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var lists = new List<ITypeSymbol>();
            bool unknown = MayRead(body, (at, m) =>
            {
                if (at is IdentifierNameSyntax && m.GetSymbolInfo(at).Symbol is ISymbol named && (named is IFieldSymbol || named is ILocalSymbol || named is IPropertySymbol || named is IParameterSymbol)
                    && (at.Parent is MemberAccessExpressionSyntax of && of.Name == at ? of : at) is var whole
                    && (Changed(whole, m) || whole.Parent is ArgumentSyntax && m.GetTypeInfo(whole).Type?.IsReferenceType == true))
                {
                    changed.Add(named.OriginalDefinition);
                    if (m.GetTypeInfo(whole).Type is ITypeSymbol list && IsShared(list))
                        lists.Add(list);
                }
                return false;
            }, model);
            return steps.SelectMany(EachTime).Any(each => unknown && !Calm(each) || MayRead(each, (at, m) => m.GetSymbolInfo(at).Symbol is ISymbol read && changed.Contains(read.OriginalDefinition)
                || lists.Any(list => MayBeOne(m.GetTypeInfo(at).Type, list)), model));
        }
    }
}
