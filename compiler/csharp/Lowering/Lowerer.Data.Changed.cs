// The game's data classes that code changes (Lowerer.Data.cs has what a data class is). C# changes the one object
// through whatever names it; the simulation keeps a value in a place, so every name has to be that place:
//
//  - `Slot slot = slots[i];` is a copy where nothing changes a `Slot` while `slot` is used, and where something does
//    it is a name for `slots[i]`, written wherever `slot` is, while the place stays where it is: a line that may
//    move it (the list shifted, the element replaced, `i` changed, a call that can do either) before a later use
//    of the name is PCS0536;
//  - `foreach (Slot slot in slots)` whose body changes its elements goes through the list by number;
//  - what an element of a list holds is changed where it is, a list in it and a list in that one's elements too; a
//    method that changes the element itself (its own, one it is handed to) has it taken out, and put back after;
//  - a method that changes what it is handed takes it `mut`;
//  - one made here (`new Slot { ... }`) is a value of the code's own until it is stored, and the place's from then on.
//
// What can't be one place is refused: an object kept in two (PCS0534), and a change the lowering can't place
// (PCS0536). A class no code changes needs none of this, and is copied (IsChanged is false of it).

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
        // ---- Which classes change, and which places are replaced ----

        bool dataStudied;
        bool? dataAny;
        // The data classes with a field some line the simulation can reach writes
        readonly HashSet<ISymbol> dataChangedDirect = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // The fields replaced whole somewhere, or whose list is shifted; and the fields written at all
        readonly HashSet<ISymbol> dataMoved = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> dataSet = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // ...and those given another value whole
        readonly HashSet<ISymbol> dataReplaced = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // The members a place names, from the last to the first: `a.b[i].c` gives `a.b[i].c`, `a.b[i]`, `a.b`, `a`.
        IEnumerable<ExpressionSyntax> Chain(ExpressionSyntax e)
        {
            for (e = ObjectOf(e); e != null;)
            {
                yield return e;
                e = e switch
                {
                    MemberAccessExpressionSyntax member => ObjectOf(member.Expression),
                    ElementAccessExpressionSyntax element => ObjectOf(element.Expression),
                    MemberBindingExpressionSyntax asked when SayCopies && AskedOf(asked) is ExpressionSyntax on => ObjectOf(on), // `held?.nums`
                    _ => null,
                };
            }
        }

        // An expression without its parentheses, and without a cast to one of the game's data classes: `((Axe)tool)` is
        // the object `tool` is, and what is changed through it is changed there
        ExpressionSyntax ObjectOf(ExpressionSyntax e)
        {
            for (e = Strip(e); e is CastExpressionSyntax cast && ModelOf(cast.SyntaxTree).GetTypeInfo(cast.Type).Type is INamedTypeSymbol to && IsDataClass(to);)
                e = Strip(cast.Expression);
            return e;
        }

        // A list's or a map's change that moves its elements or takes one away: every one but an Add at the end.
        bool Shifts(IMethodSymbol method) =>
            Changes(method) && method.Name != "Add" && method.Name != "TryAdd"
            && (method.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic" || method.IsExtensionMethod);

        // What a write of `Writes` is where a method changes what it is handed: the argument, by value.
        // (not one of `(a, b) = (b, a);`, which is given another)
        static bool IsHanded(ExpressionSyntax target) => target.Parent is ArgumentSyntax { Parent: not TupleExpressionSyntax } a && a.RefKindKeyword.IsKind(SyntaxKind.None);

        // Whether the method of the game's a list is handed to takes from it, or puts another over one of its elements.
        bool HandedShifts(ExpressionSyntax target)
        {
            if (!(target.Parent is ArgumentSyntax argument))
                return false;
            var saved = model;
            model = ModelOf(argument);
            try
            {
                if (!IsShared(model.GetTypeInfo(target).Type) || !(ParameterOf(argument) is IParameterSymbol p) || !(p.OriginalDefinition.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode body))
                    return false;
                model = ModelOf(body.SyntaxTree);
                return DataEvents(body).Any(e => e.Whole.Contains(p.OriginalDefinition, SymbolEqualityComparer.Default));
            }
            finally
            {
                model = saved;
            }
        }

        // The data classes the method of the game's a list is handed to changes the elements of (`DamageAll(units)`).
        List<INamedTypeSymbol> HandedChanges(ExpressionSyntax target)
        {
            var saved = model;
            model = ModelOf(target);
            try
            {
                if (!IsShared(model.GetTypeInfo(target).Type) || !(ParameterOf((ArgumentSyntax)target.Parent) is IParameterSymbol p) || !(p.OriginalDefinition.ContainingSymbol.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode body))
                    return new List<INamedTypeSymbol>();
                model = ModelOf(body.SyntaxTree);
                return DataEvents(body).Where(e => Same(e.Root?.OriginalDefinition, p.OriginalDefinition)).SelectMany(e => e.Of).Distinct<INamedTypeSymbol>(SymbolEqualityComparer.Default).ToList();
            }
            finally
            {
                model = saved;
            }
        }

        // Whether the game has a data class at all: where it has none, nothing here has anything to read.
        bool AnyData()
        {
            if (dataAny == null && basis != null)
                dataAny = basis.AnyData();
            if (dataAny == null)
            {
                dataAny = false;
                foreach (var tree in GameTrees())
                {
                    var m = ModelOf(tree);
                    if (tree.Declared<ClassDeclarationSyntax>().Any(c => m.GetDeclaredSymbol(c) is INamedTypeSymbol type && IsDataClass(type)))
                    {
                        dataAny = true;
                        break;
                    }
                }
            }
            return dataAny.Value;
        }

        // Every write the simulation's code can make, read once: plain C# (a method the simulation never reaches)
        // changes Unity's own objects, which the simulation's values are no part of.
        void StudyData()
        {
            if (dataStudied)
                return;
            dataStudied = true;
            if (basis != null && heard.Count == 0) // (a UnityEvent's listeners are changes once it is heard: Changes)
            {
                TakeStudiedData();
                return;
            }
            var saved = model;
            BindAhead(GameTrees().SelectMany(CodeOf).Where(member => MayWrite(member) && (!(member is MethodDeclarationSyntax method) || MethodMay(method))));
            foreach (var tree in GameTrees())
            {
                var m = model = ModelOf(tree);
                // A method is asked for before any line of it is bound, which is nearly all this costs: most of an
                // assembly can be plain C# the simulation never reaches
                foreach (var target in Writes(InReach(tree, tree.AllOf<AssignmentExpressionSyntax, PrefixUnaryExpressionSyntax, PostfixUnaryExpressionSyntax, ArgumentSyntax>())))
                {
                    bool whole = !IsHanded(target) || HandedShifts(target);
                    NoteWrite(target, m, whole);
                    if (SayCopies && whole && ShiftedList(target, IsHanded(target)) is ITypeSymbol shifted)
                        dataShifted.Add(shifted);
                }
                foreach (var call in InReach(tree, tree.All<InvocationExpressionSyntax>()))
                    if (CalledWithin(call) is ExpressionSyntax access && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, access, m))
                    {
                        NoteWrite(access, m, whole: Shifts(method));
                        if (SayCopies && Shifts(method) && ShiftedList(access, true) is ITypeSymbol shifted)
                            dataShifted.Add(shifted);
                    }
                if (SayCopies)
                    StudyNames(tree, m);
            }
            model = saved;
        }

        // A file's members that can hold code
        static IEnumerable<MemberDeclarationSyntax> CodeOf(SyntaxTree tree) =>
            tree.Declared<MemberDeclarationSyntax>().Where(member => !(member is BaseTypeDeclarationSyntax) && !(member is BaseNamespaceDeclarationSyntax));

        // Whether a member has what `Writes` and StudyData ask about
        static bool MayWrite(SyntaxNode member) =>
            member.UnderOf<AssignmentExpressionSyntax, PrefixUnaryExpressionSyntax, PostfixUnaryExpressionSyntax, ArgumentSyntax>().Any() || member.Under<InvocationExpressionSyntax>().Any();

        // Whether the simulation can run a line: one in a method it can reach, or in no method (a property's code).
        bool SimulationMay(SyntaxNode at) =>
            !(at.Ancestors().OfType<MethodDeclarationSyntax>().FirstOrDefault() is MethodDeclarationSyntax syntax) || MethodMay(syntax);

        // ...of a file's nodes, in its order: those not in a method the simulation can't reach
        IEnumerable<T> InReach<T>(SyntaxTree tree, T[] nodes) where T : SyntaxNode
        {
            if (nodes.Length == 0)
                yield break;
            var left = tree.Declared<MethodDeclarationSyntax>().Where(method => !MethodMay(method)).Select(method => method.FullSpan).ToList();
            int next = 0;
            foreach (var node in nodes)
            {
                int start = node.FullSpan.Start;
                while (next < left.Count && left[next].End <= start)
                    next++;
                if (next == left.Count || start < left[next].Start)
                    yield return node;
            }
        }

        // (by where the methods reached are declared: a big game's other methods are asked for no symbol)
        bool MethodMay(MethodDeclarationSyntax syntax)
        {
            if (reachedAt == null)
            {
                if (basis != null)
                {
                    ReachedOnce();
                    reachedAt = basis.ReachedAt();
                }
                else
                    ReachedAt();
            }
            return reachedAt.Contains(syntax);
        }

        HashSet<SyntaxNode> reachedAt;
        HashSet<SyntaxNode> ReachedAt() => reachedAt ??= new HashSet<SyntaxNode>(ReachedOnce().SelectMany(method => method.DeclaringSyntaxReferences).Select(at => at.GetSyntax(cancel)));

        void NoteWrite(ExpressionSyntax target, CachedModel m, bool whole)
        {
            bool last = true, element = false;
            var made = target.Ancestors().OfType<ConstructorDeclarationSyntax>().FirstOrDefault();
            var making = made == null ? null : m.GetDeclaredSymbol(made)?.ContainingType;
            foreach (var e in Chain(target))
            {
                if (e is ElementAccessExpressionSyntax)
                {
                    // An element replaced whole: what named the old one would name the new
                    element = last && whole;
                    last = false;
                    continue;
                }
                var symbol = m.GetSymbolInfo(e).Symbol;
                if (symbol is IFieldSymbol || symbol is IPropertySymbol)
                {
                    dataSet.Add(symbol);
                    if (last && whole || element)
                        dataMoved.Add(symbol);
                    if (last && whole && !(target.Parent is MemberAccessExpressionSyntax) && !IsHanded(target))
                        dataReplaced.Add(symbol);
                    // What a constructor sets is how the value is made
                    if (!symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol owner && IsDataClass(owner) && !Same(DataKey(owner), making == null ? null : DataKey(making)))
                        dataChangedDirect.Add(DataKey(owner));
                }
                last = element = false;
            }
        }

        // The data classes a type is or holds, through arrays, lists, maps and sets.
        static IEnumerable<INamedTypeSymbol> DataIn(ITypeSymbol type)
        {
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return DataIn(array.ElementType);
                case INamedTypeSymbol named when IsDataClass(named):
                    return new[] { DataKey(named) };
                case INamedTypeSymbol named:
                    return named.TypeArguments.SelectMany(DataIn);
            }
            return Enumerable.Empty<INamedTypeSymbol>();
        }

        // What a class keeps: the types of its fields and of the properties with no code. A closed hierarchy's are
        // every class's of it, the one value they are (Lowerer.Values.Hierarchy.cs).
        static IEnumerable<ITypeSymbol> KeptIn(INamedTypeSymbol type) =>
            KeptFamily(type) is Family family ? family.Members.SelectMany(KeptOwn) : KeptOwn(type);

        static IEnumerable<ITypeSymbol> KeptOwn(INamedTypeSymbol type)
        {
            foreach (var member in type.GetMembers())
            {
                if (member is IFieldSymbol field && !field.IsStatic && !field.IsConst && !field.IsImplicitlyDeclared)
                    yield return field.Type;
                else if (member is IPropertySymbol property && !property.IsStatic && IsAutoProperty(property))
                    yield return property.Type;
            }
        }

        // A data class some code changes, or that holds one: a copy of it could be told from the thing itself.
        bool IsChanged(ITypeSymbol type)
        {
            if (!(type is INamedTypeSymbol named) || !IsDataClass(named))
                return false;
            StudyData();
            return ChangedWithin(DataKey(named), new HashSet<ISymbol>(SymbolEqualityComparer.Default));
        }

        bool ChangedWithin(INamedTypeSymbol type, HashSet<ISymbol> seen)
        {
            if (dataChangedDirect.Contains(type))
                return true;
            if (!seen.Add(type))
                return false;
            return KeptIn(type).Any(kept => DataIn(kept).Any(inner => ChangedWithin(inner, seen)));
        }

        bool HoldsChanged(ITypeSymbol type) => type != null && DataIn(type).Any(IsChanged);

        // Whether a class's fields are among another's: `of` itself, or a class it holds.
        static bool WithinData(INamedTypeSymbol of, INamedTypeSymbol part, HashSet<ISymbol> seen = null)
        {
            if (Same(DataKey(of), DataKey(part)))
                return true;
            seen ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            if (!seen.Add(of))
                return false;
            return KeptIn(of).SelectMany(DataIn).Any(inner => WithinData(inner, part, seen));
        }

        // Two classes of which one object can be part of another.
        static bool Related(INamedTypeSymbol a, INamedTypeSymbol b) => WithinData(a, b) || WithinData(b, a);

        // ---- What runs before what ----

        static bool IsLoop(SyntaxNode node) => node is ForStatementSyntax || node is ForEachStatementSyntax || node is WhileStatementSyntax || node is DoStatementSyntax;

        // The whole expression a use is part of: what is worked out with it.
        static SyntaxNode Unit(SyntaxNode use)
        {
            var at = use;
            while (at.Parent is ExpressionSyntax || at.Parent is ArgumentSyntax || at.Parent is BaseArgumentListSyntax || at.Parent is InitializerExpressionSyntax)
                at = at.Parent;
            return at;
        }

        // Whether `node` may run after `from` (null: from the method's start) and before `use`, or with it: before it
        // in the text, in the same expression, or anywhere in a loop both are in that `from` is outside of.
        static bool MayComeBefore(SyntaxNode node, SyntaxNode from, SyntaxNode use)
        {
            // What the use is handed to runs after it is read
            if (node.Span.Contains(use.Span))
                return false;
            if (node.Ancestors().Any(loop => IsLoop(loop) && loop.Span.Contains(use.Span) && (from == null || !loop.Span.Contains(from.Span))))
                return true;
            if (node.SpanStart >= (from?.Span.End ?? 0) && node.SpanStart < use.SpanStart)
                return from == null || !NeverAfter(use, node, from);
            return Unit(use).Span.Contains(node.Span) && (from == null || node.SpanStart >= from.Span.End);
        }

        // ---- What a body does to the game's data ----

        sealed class DataEvent
        {
            public SyntaxNode Node;
            public readonly List<ISymbol> Whole = new List<ISymbol>();              // Replaced whole, or its list shifted
            public readonly List<ISymbol> Replaced = new List<ISymbol>();           // Given another value whole
            public readonly List<ISymbol> Grown = new List<ISymbol>();              // A list added to
            public readonly List<ISymbol> Through = new List<ISymbol>();            // The locals the place written is named by
            public readonly List<INamedTypeSymbol> Of = new List<INamedTypeSymbol>();   // The data classes it changes
            public readonly HashSet<ISymbol> Fields = new HashSet<ISymbol>(SymbolEqualityComparer.Default);   // ...the fields of theirs
            public bool AnyField;                                                   // ...any field of theirs: it is handed to a method that changes it
            public ISymbol Root;                                                    // What the place written is reached from
            public readonly List<ITypeSymbol> Shifted = new List<ITypeSymbol>();    // The types of the lists it shifts (Lowerer.Sharing.cs)
            public readonly List<ITypeSymbol> ShiftedByName = new List<ITypeSymbol>();  // ...of those that a name of the code's own says
            public bool Reaches;                                                    // Code that can reach any entity's fields; a wait
            public IMethodSymbol Calls;                                             // ...the method it runs, where that is known (RunsOf)
        }

        Dictionary<SyntaxNode, List<DataEvent>> dataEvents = new Dictionary<SyntaxNode, List<DataEvent>>(), dataEventsNamed = new Dictionary<SyntaxNode, List<DataEvent>>();
        bool dataNamed; // Read with every local that is declared with a place as a name for it, until which are not is known (Lowerer.Data.GivenUp.cs)

        T WithNames<T>(System.Func<T> read)
        {
            if (dataNamed)
                return read();
            var (events, runs) = (dataEvents, dataRuns);
            (dataNamed, dataEvents, dataRuns) = (true, dataEventsNamed, dataRunsNamed);
            try
            {
                return read();
            }
            finally
            {
                (dataNamed, dataEvents, dataRuns) = (false, events, runs);
            }
        }

        List<DataEvent> DataEvents(SyntaxNode scope)
        {
            if (dataEvents.TryGetValue(scope, out var events))
                return events;
            dataEvents[scope] = events = new List<DataEvent>();
            // `self`: what is written is the thing itself (a method of its own that changes it, a method it is handed to)
            void written(SyntaxNode node, ExpressionSyntax target, bool whole, bool self)
            {
                var noted = new DataEvent { Node = node };
                noted.Root = RootOf(target, noted.Through);
                bool last = true, element = false;
                if (self && model.GetTypeInfo(target).Type is INamedTypeSymbol changed && IsDataClass(changed))
                    noted.Of.Add(changed.OriginalDefinition);
                if (IsHanded(target))
                {
                    noted.Of.AddRange(HandedChanges(target));
                    noted.AnyField = true;
                }
                if (SayCopies && whole)
                    NoteShifted(noted, target, self);
                var parts = new Queue<ExpressionSyntax>(Chain(target));
                for (int guard = 0; parts.Count > 0 && guard < 256; guard++)
                {
                    var e = parts.Dequeue();
                    if (e is ElementAccessExpressionSyntax)
                    {
                        element = last && whole;
                        last = false;
                        continue;
                    }
                    // (`var kept = bag.items; kept.Add(1);`: `kept`, and what it names)
                    var under = parts.Count == 0 && !(last && whole && !self) && model.GetSymbolInfo(e).Symbol is ILocalSymbol named && !Reassigned(named) ? NamesPlace(named) : null;
                    if (model.GetSymbolInfo(e).Symbol is ISymbol symbol && (symbol is IFieldSymbol || symbol is IPropertySymbol || symbol is ILocalSymbol || symbol is IParameterSymbol))
                    {
                        if (last && whole && !self)
                            noted.Replaced.Add(symbol);
                        if (last && whole || element)
                            noted.Whole.Add(symbol);
                        else if (last && self && IsShared(model.GetTypeInfo(e).Type))
                            noted.Grown.Add(symbol);
                        if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && symbol.ContainingType is INamedTypeSymbol owner && IsDataClass(owner))
                        {
                            noted.Of.Add(owner.OriginalDefinition);
                            noted.Fields.Add(symbol.OriginalDefinition);
                        }
                    }
                    if (under != null)
                        parts = new Queue<ExpressionSyntax>(Chain(under));
                    else
                        last = element = false;
                }
                events.Add(noted);
            }
            foreach (var target in Writes(scope))
                written(Writing(target), target, whole: !IsHanded(target) || HandedShifts(target), self: IsHanded(target));
            foreach (var node in scope.DescendantNodes())
            {
                switch (node)
                {
                    case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol method:
                        if (CalledWithin(call) is ExpressionSyntax access && Changes(method, access))
                            written(call, access, whole: Shifts(method), self: true);
                        if (ReachesEntities(method))
                            events.Add(new DataEvent { Node = call, Reaches = true, Calls = method });
                        // A value's own method that changes it (`bag.Boost()`), by its lines: what of it they change
                        else if (!method.IsStatic && method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method) && Changes(method, CalledWithin(call)))
                            events.Add(new DataEvent { Node = call, Calls = method });
                        break;
                    case YieldStatementSyntax _:
                    case AwaitExpressionSyntax _:
                        events.Add(new DataEvent { Node = node, Reaches = true });
                        break;
                    // A property with code of an identity is a call of its `get`
                    case IdentifierNameSyntax name when !(name.Parent is InvocationExpressionSyntax) && model.GetSymbolInfo(name).Symbol is IPropertySymbol read && !read.IsStatic
                        && read.DeclaringSyntaxReferences.Length > 0 && IsIdentity(read.ContainingType) && !IsAutoProperty(read):
                        events.Add(new DataEvent { Node = name, Reaches = true, Calls = Writes(scope).Any(w => Chain(w).Contains(name)) ? null : read.GetMethod });
                        break;
                }
            }
            return events;
        }

        // What writes a place: the assignment, the `++`, the call it is handed to. What the statement reads of the
        // place is read before it.
        static SyntaxNode Writing(ExpressionSyntax target) => target.Parent switch
        {
            AssignmentExpressionSyntax a when a.Left == target => a,
            PrefixUnaryExpressionSyntax u => u,
            PostfixUnaryExpressionSyntax u => u,
            ArgumentSyntax argument when argument.Parent?.Parent is InvocationExpressionSyntax call => call,
            _ => target,
        };

        // Whether an event may change an object of `type`, or one it holds.
        bool MayChange(DataEvent e, INamedTypeSymbol type) => (e.Reaches || e.Calls != null ? RunsOf(e.Calls) : e) is not DataEvent known || known.Of.Any(changed => WithinData(type, changed));

        // Whether an event may move what a place is reached through: `holders`, what its numbers read (`counts`), or the
        // lists whose lengths they do. `reachable`: whether code that isn't known can.
        bool MayMove(DataEvent e, HashSet<ISymbol> holders, HashSet<ISymbol> counts, HashSet<ISymbol> lengths, bool reachable) =>
            (e.Reaches || e.Calls != null ? RunsOf(e.Calls) : e) is not DataEvent known ? reachable : known.Whole.Any(s => holders.Contains(s) || counts.Contains(s)) || known.Grown.Any(lengths.Contains);

        Dictionary<IMethodSymbol, DataEvent> dataRuns = new Dictionary<IMethodSymbol, DataEvent>(SymbolEqualityComparer.Default), dataRunsNamed = new Dictionary<IMethodSymbol, DataEvent>(SymbolEqualityComparer.Default);

        // Every body a call of a method can run: its own, and those of the game's classes that override it. Null where
        // they aren't known: an interface's method, one whose class isn't the game's.
        List<IMethodSymbol> BodiesOf(IMethodSymbol method)
        {
            if (!Overridable(method) || method.IsSealed || method.ContainingType.IsSealed)
                return new List<IMethodSymbol> { method };
            var filling = IsIdentity(method.ContainingType) ? OverridesOf(method).Prepend(method) : FamilyFilling(method);
            var bodies = filling.Select(m => m.OriginalDefinition).Where(m => !m.IsAbstract).ToList();
            return bodies.Count > 0 ? bodies : null;
        }

        // What a method of the game's changes, with all it calls. Null where that can't be told: a delegate, an
        // interface's method, a wait, a list changed by a name of the method's own.
        DataEvent RunsOf(IMethodSymbol method)
        {
            if (method == null || method.MethodKind == MethodKind.DelegateInvoke)
                return null;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (dataRuns.TryGetValue(method, out var known))
                return known;
            var all = new DataEvent { Node = null };
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var left = new Queue<IMethodSymbol>();
            bool run(IMethodSymbol called)
            {
                if (!(BodiesOf(called) is List<IMethodSymbol> bodies))
                    return false;
                foreach (var body in bodies.Where(seen.Add))
                    left.Enqueue(body);
                return true;
            }
            if (!run(method))
                return dataRuns[method] = null;
            var saved = model;
            try
            {
                while (left.Count > 0)
                {
                    var next = left.Dequeue();
                    var syntax = next.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                    if (syntax == null)
                        return dataRuns[method] = null;
                    model = ModelOf(syntax.SyntaxTree);
                    foreach (var e in DataEvents(syntax))
                    {
                        if (e.Reaches || e.Calls != null)
                        {
                            if (e.Calls == null || e.Calls.MethodKind == MethodKind.DelegateInvoke)
                                return dataRuns[method] = null;
                            if (!run((e.Calls.ReducedFrom ?? e.Calls).OriginalDefinition))
                                return dataRuns[method] = null;
                            continue;
                        }
                        if (e.Whole.Concat(e.Grown).Any(s => s is IParameterSymbol p && IsShared(p.Type) || s is ILocalSymbol l && IsShared(l.Type) && !(BoundTo(l) is ExpressionSyntax bound && IsMade(bound))))
                            return dataRuns[method] = null;
                        all.Whole.AddRange(e.Whole);
                        all.Replaced.AddRange(e.Replaced);
                        all.Grown.AddRange(e.Grown);
                        all.Shifted.AddRange(e.Shifted);
                        all.ShiftedByName.AddRange(e.ShiftedByName);
                        all.Of.AddRange(e.Of);
                        all.Fields.UnionWith(e.Fields);
                        all.AnyField |= e.AnyField;
                    }
                }
            }
            finally
            {
                model = saved;
            }
            return dataRuns[method] = all;
        }

        // Whether a call runs code that can reach the fields of entities, and so change a list or what counts into
        // it: an identity's own method, a function handed the World, a component or the match's statics, a delegate.
        // A function that is handed only values can change none of them (what it is handed by `ref` is a write here).
        bool ReachesEntities(IMethodSymbol method)
        {
            if (method.MethodKind == MethodKind.DelegateInvoke)
                return true;
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            if (method.DeclaringSyntaxReferences.Length == 0 || IsGenerated(method))
                return false;
            if (!method.IsStatic && IsIdentity(method.ContainingType))
                return true;
            if (method.Parameters.Any(p => IsPurr(p.Type, "World") || IsIdentity(p.Type) || p.Type is INamedTypeSymbol q && IsPurr(q, "Query")))
                return true;
            // A value's own method reaches its fields and what it is handed, and nothing else
            if (!method.IsStatic)
                return false;
            return !facts.TryGetValue(method, out var known) || known.Hidden;
        }

        // What a call runs that `asked` holds of: the first such node of the method's own lines, or of what it calls.
        // `unknown` where what runs can't be told: a delegate, one another class may override, a wait.
        // Null for none. (`asked` reads the tree through `model`.)
        SyntaxNode RunsThrough(IMethodSymbol method, Func<SyntaxNode, bool> asked, SyntaxNode unknown)
        {
            var seen = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);
            var left = new Queue<IMethodSymbol>(new[] { method });
            var saved = model;
            try
            {
                while (left.Count > 0)
                {
                    var next = left.Dequeue();
                    next = (next.ReducedFrom ?? next).OriginalDefinition;
                    if (!seen.Add(next))
                        continue;
                    if (next.MethodKind == MethodKind.DelegateInvoke)
                        return unknown;
                    var syntax = next.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
                    if (syntax == null)
                        continue; // .NET's and the engine's own
                    // A virtual method of a value's: whichever class of the game's the value is, it runs one of these
                    if (!IsIdentity(next.ContainingType) && KeptFamily(next.ContainingType) is Family family && family.SlotOf.TryGetValue(next, out var slot))
                    {
                        foreach (var over in family.SlotOf.Where(o => Same(o.Value, slot)).Select(o => o.Key))
                            left.Enqueue(over);
                    }
                    // ...and one of an identity's, the same
                    else if (IsIdentity(next.ContainingType) && BodiesOf(next) is List<IMethodSymbol> bodies)
                    {
                        foreach (var over in bodies)
                            left.Enqueue(over);
                    }
                    else if (next.IsAbstract || (next.IsVirtual || next.IsOverride) && !next.IsSealed && !next.ContainingType.IsSealed)
                        return unknown;
                    model = ModelOf(syntax.SyntaxTree);
                    foreach (var n in syntax.DescendantNodes())
                    {
                        if (n is AwaitExpressionSyntax || n is YieldStatementSyntax)
                            return unknown;
                        if (asked(n))
                            return n;
                        if (!(n is SimpleNameSyntax || n is ElementAccessExpressionSyntax || n is BaseObjectCreationExpressionSyntax || n is InvocationExpressionSyntax))
                            continue;
                        var symbol = model.GetSymbolInfo(n).Symbol;
                        if (symbol is IMethodSymbol called)
                            left.Enqueue(called);
                        else if (symbol is IPropertySymbol property && property.DeclaringSyntaxReferences.Length > 0 && !IsAutoProperty(property))
                        {
                            if (property.GetMethod != null)
                                left.Enqueue(property.GetMethod);
                            if (property.SetMethod != null)
                                left.Enqueue(property.SetMethod);
                        }
                        else if (symbol is IEventSymbol)
                            return unknown;
                    }
                }
            }
            finally
            {
                model = saved;
            }
            return null;
        }

        // `units.Count`: how many a list has, which an element changed or out of it for a statement leaves as it was.
        static bool Counted(SyntaxNode list)
        {
            while (list.Parent is MemberAccessExpressionSyntax on && on.Name == list)
                list = on;
            return list.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Count" or "Length" } } } read && read.Expression == list && !(read.Parent is InvocationExpressionSyntax);
        }

        // Whether an expression is a way to an object of a data class, or to what holds one, other than by what its
        // method is handed or made.
        bool OtherWay(SyntaxNode n, INamedTypeSymbol type) =>
            n is ExpressionSyntax e && (e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax || e is ElementAccessExpressionSyntax)
            && !(e.Parent is MemberAccessExpressionSyntax parent && parent.Name == e) && !(model.GetSymbolInfo(e).Symbol is INamedTypeSymbol) && !(model.GetSymbolInfo(e).Symbol is IMethodSymbol)
            && model.GetTypeInfo(e).Type is ITypeSymbol reached && DataIn(reached).Any(found => Related(type, found))
            && !Counted(e) && OwnedLocal(Chain(e).Last()) == null && !(RootOf(e) is ILocalSymbol made && BoundTo(made) is ExpressionSyntax bound && IsMade(bound));

        // ---- What a local holds ----

        // What a local is declared with.
        static ExpressionSyntax BoundTo(ILocalSymbol local) =>
            local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax v && v.Initializer != null ? Strip(v.Initializer.Value) : null;

        // A value nobody holds yet: made with `new`, or what a method of the game's gives (one that returns a data
        // class returns one it made: DataReturned). What .NET's own gives (`list.Find(...)`) is an element kept.
        bool IsMade(ExpressionSyntax e)
        {
            switch (Strip(e))
            {
                case BaseObjectCreationExpressionSyntax _:
                case ArrayCreationExpressionSyntax _:
                case ImplicitArrayCreationExpressionSyntax _:
                case InitializerExpressionSyntax _:
                    return true;
                case InvocationExpressionSyntax call:
                    // (`line.Dequeue()` takes it out of the queue)
                    return model.GetSymbolInfo(call).Symbol is IMethodSymbol method && (method.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(method)
                        || IsQueue(method.ContainingType) && method.Name == "Dequeue" || IsStack(method.ContainingType) && method.Name == "Pop");
                case ConditionalExpressionSyntax either:
                    return IsMade(either.WhenTrue) && IsMade(either.WhenFalse);
                case SwitchExpressionSyntax picked:
                    return picked.Arms.All(arm => IsMade(arm.Expression));
            }
            return false;
        }

        // The local that holds a value made here, where `e` names one: itself, or another name for it. Or a parameter,
        // whose method stores it (Lowerer.Data.Handed.cs).
        ISymbol OwnedLocal(ExpressionSyntax e)
        {
            if (Strip(e) is IdentifierNameSyntax given && model.GetSymbolInfo(given).Symbol is IParameterSymbol handed)
                return IsHandedOver(handed) ? handed : null;
            for (int guard = 0; guard < 16 && Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local; guard++)
            {
                if (IsTakenOut(local))
                    return local;
                var bound = BoundTo(local);
                if (bound == null)
                    return null;
                if (IsMade(bound))
                    return CopiesList(bound) ? null : local;
                e = bound;
            }
            return null;
        }

        bool IsFreshData(ExpressionSyntax e) => IsMade(e) || OwnedLocal(e) != null;

        // The place a local names in C#, where it is declared with one and is the object or the list kept there.
        ExpressionSyntax NamesPlace(ILocalSymbol local) => SwitchedPlace(local) is ExpressionSyntax switched ? switched :
            BoundTo(local) is ExpressionSyntax bound && (IsDataClass(local.Type) || IsShared(local.Type)) && IsPlace(bound) && (dataNamed || !IsTakenOut(local)) ? bound : null;

        // The place a write through a local of a data class is a write of, for the study, which reads a method
        // before any of it is written: what the local is declared with where that is a place, or the list a loop
        // goes through. Null for a local that holds a value of the code's own, and for any other local.
        ExpressionSyntax DataWrittenThrough(ILocalSymbol local, CachedModel of)
        {
            if (!IsDataClass(local.Type) && (!IsShared(local.Type) || Reassigned(local, of)))
                return null;
            var declared = local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (SwitchedPlace(local) is ExpressionSyntax switched)
                return switched;
            if (declared is ForEachStatementSyntax loop)
                return IsDataClass(local.Type) ? LoopedPlace(loop, of) : null;
            if (IsDataClass(local.Type) && FoundList(local, of) is ExpressionSyntax found)
                return found;
            if (!(declared is VariableDeclaratorSyntax v) || v.Initializer == null)
                return null;
            var saved = model;
            model = of;
            try
            {
                var value = Strip(v.Initializer.Value);
                return IsPlace(value) ? value : null;
            }
            finally
            {
                model = saved;
            }
        }

        // What a place is reached from: a parameter, a field, a local of the code's own; through the locals that
        // name a place, and through a loop's element to the list it goes through.
        ISymbol RootOf(ExpressionSyntax e, List<ISymbol> through = null)
        {
            for (int guard = 0; guard < 16; guard++)
            {
                var symbol = model.GetSymbolInfo(Chain(e).Last()).Symbol;
                if (symbol is ILocalSymbol local)
                {
                    through?.Add(local);
                    if (NamesPlace(local) is ExpressionSyntax place)
                    {
                        e = place;
                        continue;
                    }
                    if (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ForEachStatementSyntax loop && IsDataClass(local.Type))
                    {
                        e = LoopedPlace(loop, model);
                        continue;
                    }
                    if (FoundList(local, model) is ExpressionSyntax found)
                    {
                        e = found;
                        continue;
                    }
                }
                return symbol;
            }
            return null;
        }

        // ...and through what a list's or a query's lambda is handed to the list it is asked of: `e` of
        // `creep.effects.Any(e => e.kind == 1)` is reached from `creep`.
        ISymbol ElementRoot(ExpressionSyntax e)
        {
            var root = RootOf(e);
            for (int guard = 0; guard < 16; guard++)
            {
                if (!(root is IParameterSymbol { ContainingSymbol: IMethodSymbol { MethodKind: MethodKind.AnonymousFunction } } handed)
                    || !(handed.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax().FirstAncestorOrSelf<AnonymousFunctionExpressionSyntax>() is { Parent: ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } } })
                    || !(AskedOf(call, HandsElements) is ExpressionSyntax list))
                    return root;
                while (Strip(list) is InvocationExpressionSyntax before && AskedOf(before, GivesElements) is ExpressionSyntax its)
                    list = its;
                root = RootOf(list);
            }
            return root;
        }

        // A query each of whose elements its lambda makes, so nobody else holds one:
        // `names.Select(n => new Station(n)).ToList()`.
        bool GivesNew(ExpressionSyntax e)
        {
            while (Strip(e) is InvocationExpressionSyntax call)
            {
                if (AskedOf(call, SelectsElements) != null)
                    return call.ArgumentList.Arguments is { Count: 1 } only && only[0].Expression is LambdaExpressionSyntax { ExpressionBody: ExpressionSyntax made } && IsMade(made);
                if (!(AskedOf(call, GivesElements) is ExpressionSyntax its))
                    return false;
                e = its;
            }
            return false;
        }

        // Whether a use is in the lambda of a query or a list's method, which runs it for each element, of what is
        // declared outside it.
        bool PerElement(ExpressionSyntax use, SyntaxNode declared) =>
            use.Ancestors().OfType<LambdaExpressionSyntax>().Any(lambda => !lambda.Span.Contains(declared.Span) && lambda.Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax call } }
                && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && !IsGames(method) && (IsLinq(method) || method.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic"));

        static readonly HashSet<string> SelectsElements = new HashSet<string> { "Select", "ConvertAll" };

        // What .NET's own method of one of these names is called on. Null for any other.
        ExpressionSyntax AskedOf(InvocationExpressionSyntax call, HashSet<string> names) =>
            call.Expression is MemberAccessExpressionSyntax on && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && !IsGames(method) && names.Contains(method.Name) ? on.Expression : null;

        // The queries that give some of a list's own elements
        static readonly HashSet<string> GivesElements = new HashSet<string>
        {
            "Where", "FindAll", "OrderBy", "OrderByDescending", "ThenBy", "ThenByDescending", "Skip", "SkipWhile", "Take", "TakeWhile", "Reverse", "ToList", "ToArray",
        };

        // ...and all whose lambda is handed the elements, and nothing else that is kept
        static readonly HashSet<string> HandsElements = new HashSet<string>(GivesElements)
        {
            "Any", "All", "Count", "First", "FirstOrDefault", "Last", "LastOrDefault", "Single", "SingleOrDefault", "Sum", "Min", "Max", "Average", "Select",
            "Exists", "Find", "FindIndex", "FindLast", "FindLastIndex", "RemoveAll", "TrueForAll", "ForEach", "Sort",
        };

        // ---- A name for a place ----

        // The locals that name a place of a changed class, and the place each names as C# wrote it
        readonly Dictionary<ISymbol, ExpressionSyntax> dataAliases = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // The loops that go through a list by number, by the local each names its element with
        sealed class DataLoopOf
        {
            public ExpressionSyntax Source;
            public string Number;
        }

        readonly Dictionary<ISymbol, DataLoopOf> dataLoops = new Dictionary<ISymbol, DataLoopOf>(SymbolEqualityComparer.Default);

        // A local of a changed class: null where it is a value of the code's own (made here, or a copy nothing can
        // tell from the thing), "" where it is a name for the place it is bound to, written as that place wherever
        // it is read, and the declaration writes nothing.
        string DataLocal(VariableDeclaratorSyntax v, ILocalSymbol local)
        {
            if (SayCopies || !IsChanged(local.Type)) // (Said as it's written, purrc works out what it names: Lowerer.Sharing.cs)
                return null;
            string type = local.Type.Name;
            if (v.Initializer == null)
            {
                RefuseAt(v, "PCS0536", $"Initialize `{local.Name}` where you declare it: `{type} {local.Name} = list[i];`. Or store the index and use `list[index]`.");
                return "";
            }
            var value = Strip(v.Initializer.Value);
            // `null` is said where it is written (PCS0535)
            if (IsNull(value) || IsMade(value) || IsTakenOut(local))
                return null;
            // `(open ? door : gate).hits++;`, which was read as a change of a local with what it picks
            if (IsMadeThere(value) && !(value is BaseObjectCreationExpressionSyntax) && OwnText(v.Identifier) != local.Name)
            {
                RefuseAt(value, "PCS0536", $"`{Short(value)}` gives a copy, so this change is lost. Change each `{type}` in an `if` of its own.");
                return "";
            }
            if (!IsPlace(value))
            {
                RefuseAt(value, "PCS0536", $"`{local.Name}` would be a copy: a change to it, or to the one it's of, wouldn't show in the other. " + (PutThereFirst(value, local.Name) is string there ? there : value is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetValueOrDefault" } } } from } asked
                    ? $"Ask for it by its key: `if ({from.Expression}.TryGetValue({asked.ArgumentList.Arguments[0]}, out var {local.Name}))`."
                    : $"Initialize it from one place: `{type} {local.Name} = list[i];`"));
                return "";
            }
            // Given another later: said where it is (PCS0534)
            if (Reassigned(local))
                return "";
            var scope = v.Ancestors().OfType<MemberDeclarationSyntax>().First();
            var uses = scope.Under<IdentifierNameSyntax>()
                .Where(id => id.Identifier.ValueText == local.Name && id.SpanStart > v.Span.End && Same(model.GetSymbolInfo(id).Symbol, local)).ToList();
            var of = ((INamedTypeSymbol)local.Type).OriginalDefinition;
            var events = DataEvents(scope);
            // Nothing changes one while the local is used: the value it has here is all the code can see of it
            if (!events.Any(e => MayChange(e, of) && (e.Through.Contains(local, SymbolEqualityComparer.Default) || uses.Any(use => MayComeBefore(e.Node, v, use)))))
                return null;
            // `Rows()[0].gem`, `bag.Where(...).ToList()[0].gem`: in no place that can be named
            if (Chain(value).Last() is ExpressionSyntax start && !(start is IdentifierNameSyntax || start is InstanceExpressionSyntax || model.GetSymbolInfo(start).Symbol is INamedTypeSymbol))
            {
                if (IsMade(start))
                    return null;
                RefuseAt(start, "PCS0536", $"`{local.Name}` would be a copy: a change to it, or to the one it's of, wouldn't show in the other. Store what it is in first: `var {(IsDataClass(model.GetTypeInfo(start).Type) ? "from" : "list")} = {Short(start)};`");
                return "";
            }
            dataAliases[local] = value;
            AliasSteady(local, uses, v, value, events);
            return "";
        }

        // Set while a place is written for a local that names it: what it says is said once, however often the
        // local is read (Report)
        int naming;

        // A local that names a place, written as the place where the local is read: in an Edit's block the place is
        // the block's own, after a change it is read again, and while its element is out of its list it is the local
        // the element is in (dataTaken). Null for any other local.
        string DataNamed(IdentifierNameSyntax id, ILocalSymbol local)
        {
            if (foundObjects.Contains(local)) // (Lowerer.Data.Found.cs)
                return local.Name + "!";
            if (dataAliases.Count == 0 && dataLoops.Count == 0)
                return null;
            DataLoopOf loop = null;
            if (!dataAliases.TryGetValue(local, out var place) && !dataLoops.TryGetValue(local, out loop))
                return null;
            var kept = place ?? loop.Source;
            // A place of another entity's is changed in a statement of its own, which is an Edit (WriteOf)
            if (code != null && Target(kept) is Held held && EditingOf(held) == null && IsChanged(id))
                return RefuseAt(id, "PCS0528", $"`{id}` refers to `{Brief(kept)}`{(loop != null ? "'s elements" : "")} on another entity, so changing it must be its own statement. Move the change to its own line and use the result here.");
            naming++;
            try
            {
                return loop != null ? Listed(kept) + "[" + loop.Number + "]" : Expression(kept);
            }
            finally
            {
                naming--;
            }
        }

        // The place a local names, where it names one: what a write through the local is a write of.
        ExpressionSyntax DataPlace(ExpressionSyntax e) =>
            (dataAliases.Count > 0 || dataLoops.Count > 0) && e is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local
                ? dataAliases.TryGetValue(local, out var place) ? place : dataLoops.TryGetValue(local, out var loop) ? loop.Source : null
                : null;

        // The fields and locals a place is kept in, and those that count into its lists: through the locals that name
        // a place. `worked` is given an index that code works out.
        void PlaceSymbols(ExpressionSyntax place, HashSet<ISymbol> holders, HashSet<ISymbol> counts, ref ArgumentSyntax worked, int depth = 0)
        {
            foreach (var part in Chain(place))
            {
                if (part is ElementAccessExpressionSyntax element)
                {
                    foreach (var argument in element.ArgumentList.Arguments)
                    {
                        if (!IsPlainIndex(argument.Expression))
                            worked ??= argument;
                        foreach (var read in argument.Expression.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                            if (model.GetSymbolInfo(read).Symbol is ISymbol counted && (counted is IFieldSymbol || counted is IPropertySymbol || counted is ILocalSymbol || counted is IParameterSymbol))
                                counts.Add(counted);
                    }
                    continue;
                }
                if (!(model.GetSymbolInfo(part).Symbol is ISymbol holder) || !(holder is IFieldSymbol || holder is IPropertySymbol || holder is ILocalSymbol || holder is IParameterSymbol))
                    continue;
                holders.Add(holder);
                if (holder is ILocalSymbol local && depth < 16)
                {
                    if (dataLoops.TryGetValue(local, out var loop))
                        PlaceSymbols(loop.Source, holders, counts, ref worked, depth + 1);
                    else if (NamesPlace(local) is ExpressionSyntax under)
                        PlaceSymbols(under, holders, counts, ref worked, depth + 1);
                }
            }
        }

        // The lists whose lengths a place's numbers read (`items[items.Count - 1]`, `items[^1]`): one added to moves it.
        IEnumerable<ISymbol> LengthsRead(ExpressionSyntax place)
        {
            var of = place.DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>().Where(read => read.Name.Identifier.ValueText is "Count" or "Length").Select(read => read.Expression)
                .Concat(place.DescendantNodesAndSelf().OfType<ElementAccessExpressionSyntax>().Where(at => at.ArgumentList.Arguments.Any(a => Strip(a.Expression).IsKind(SyntaxKind.IndexExpression))).Select(at => at.Expression)).ToList();
            for (int i = 0; i < of.Count && i < 32; i++)
            {
                if (!(model.GetSymbolInfo(Chain(of[i]).First()).Symbol is ISymbol list))
                    continue;
                yield return list;
                if (list is ILocalSymbol local && NamesPlace(local) is ExpressionSyntax under)
                    of.Add(under);
            }
        }

        // An index that is the same wherever it is read: names and numbers, no call and no change.
        static bool IsPlainIndex(ExpressionSyntax index) =>
            !index.DescendantNodesAndSelf().Any(n => n is InvocationExpressionSyntax || n is AssignmentExpressionSyntax || n is PostfixUnaryExpressionSyntax p && !p.IsKind(SyntaxKind.SuppressNullableWarningExpression)
                || n is PrefixUnaryExpressionSyntax u && (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression)) || n is AwaitExpressionSyntax);

        // A name for a place stands for it while the place is where it was: the first use that may come after a line
        // that moves it is refused (PCS0536). `from` is where the name is bound.
        // False where one was.
        bool AliasSteady(ILocalSymbol local, List<IdentifierNameSyntax> uses, SyntaxNode from, ExpressionSyntax place, List<DataEvent> events)
        {
            if (!(Unsteady("`" + local.Name + "`", $"can change what `{local.Name}` refers to. Finish using `{local.Name}` before that line, or read `{place}` again after it.", uses, from, place, events) is (SyntaxNode at, string text)))
                return true;
            RefuseAt(at, "PCS0536", text);
            return false;
        }

        // What moves a place before a use of its name, as the use is told (`says`: of the line that does); null where
        // nothing does. `key`: what the place is at in its dictionary.
        (SyntaxNode At, string Text)? Unsteady(string name, string says, List<IdentifierNameSyntax> uses, SyntaxNode from, ExpressionSyntax place, List<DataEvent> events, ExpressionSyntax key = null)
        {
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(place, holders, counts, ref worked);
            if (key != null)
                foreach (var read in key.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                    if (model.GetSymbolInfo(read).Symbol is ISymbol part && (part is IFieldSymbol || part is IPropertySymbol || part is ILocalSymbol || part is IParameterSymbol))
                        counts.Add(part);
            if (worked != null)
                return (worked, $"The index `{worked}` can change between uses of {name}. Store it in a local first: `int index = {worked};`");
            StudyData();
            var counted = counts.FirstOrDefault(s => !(s is ILocalSymbol) && !(s is IParameterSymbol) && dataSet.Contains(s));
            bool reachable = counted != null || holders.Any(s => !(s is ILocalSymbol) && !(s is IParameterSymbol) && dataMoved.Contains(s));
            var lengths = new HashSet<ISymbol>(LengthsRead(place).Concat(key == null ? Enumerable.Empty<ISymbol>() : LengthsRead(key)), SymbolEqualityComparer.Default);
            var lists = SayCopies ? NamedLists(place) : null; // (Lowerer.Sharing.cs)
            var moving = events.Where(e => MayMove(e, holders, counts, lengths, reachable) || lists != null && ShiftedByOther(e, lists)).ToList();
            if (moving.Count == 0)
                return null;
            foreach (var use in uses)
            {
                var moved = moving.FirstOrDefault(e => MayComeBefore(e.Node, from, use));
                if (moved == null)
                    continue;
                int line = moved.Node.GetLocation().GetLineSpan().StartLinePosition.Line + 1;
                return (use, $"Line {line} {says}");
            }
            return null;
        }

        // ---- A loop that changes its elements ----

        // `foreach (Slot slot in slots)` of a changed class, where the body changes one or runs code that may: a
        // loop by number, `slot` the name of `slots[n]`. False for any other loop.
        bool DataLoop(ForEachStatementSyntax loop, int depth)
        {
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol each) || !IsDataClass(each.Type))
                return false;
            bool found = FoundIn(loop, each);
            if (!found && !IsChanged(each.Type))
                return false;
            var element = ((INamedTypeSymbol)each.Type).OriginalDefinition;
            var events = DataEvents(loop.Statement);
            if (!found && !events.Any(e => MayChange(e, element)))
                return false;
            var tests = new List<LambdaExpressionSyntax>();
            var source = LoopedPlace(loop, model, tests);
            // (A list with a name of its own here: what the body does to the place it was in is nothing to the loop)
            bool held = SayCopies && dataTaken.ContainsKey(source);
            if (SayCopies && !held && LoopHeld(loop, source, depth))
                return true;
            if (held)
            {
            }
            else if (!IsPlace(source) || !IsCollection(model.GetTypeInfo(source).Type, "List") && !IsArray(source))
            {
                // (`foreach (var s in byId.Values) { s.count++; byId = new ...; }`: said by LoopOverOld)
                if (SayCopies || source is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Values" } } } values && MapOf(values.Expression) != null && GivenOther(loop, Strip(values.Expression)) != null)
                    return false;
                RefuseAt(loop.Expression, "PCS0536", $"To change `{element.Name}` values in a loop, loop over the stored list directly: `foreach ({element.Name} {each.Name} in list)`.");
                return true;
            }
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            PlaceSymbols(source, holders, counts, ref worked);
            var shifted = held ? null : events.FirstOrDefault(e => e.Whole.Any(s => holders.Contains(s) || counts.Contains(s)) || e.Grown.Any(s => holders.Contains(s)));
            // (`items.Remove(item); break;`: the loop is over. Where `item` is the object itself it is there after that, too)
            if (shifted != null && !(LoopEnds(shifted.Node, loop) is BlockSyntax ended && (SayCopies && !found || !NamesOf(each, loop).Any(use => use.SpanStart > shifted.Node.Span.End && ended.Span.Contains(use.Span)))))
            {
                RefuseAt(shifted.Node, "PCS0536", $"`{Brief(shifted.Node)}` changes the list while `foreach` is looping over it. Use `for (int i = {source}.Count - 1; i >= 0; i--)` instead.");
                return true;
            }
            // ...and a method that does, with the element read after it
            if (!SayCopies && Unthis(source) is IdentifierNameSyntax kept && loop.Statement.Under<InvocationExpressionSyntax>().FirstOrDefault(call => MovesOwn(call, model.GetSymbolInfo(kept).Symbol, new HashSet<ISymbol>(SymbolEqualityComparer.Default))
                && NamesOf(each, loop).Any(use => MayComeBefore(call, loop.Expression, use))) is InvocationExpressionSyntax takes)
            {
                RefuseAt(takes, "PCS0536", $"`{Brief(takes)}` changes `{source}` while `foreach` is looping over it, so `{each.Name}` may be another after it. Read what you need of `{each.Name}` before that line.");
                return true;
            }
            string number = FreshName(loop, each.Name + "At"), list = Listed(source);
            dataLoops[each] = new DataLoopOf { Source = source, Number = number };
            string head = "for (int " + number + " = 0; " + number + " < " + list + ".count; " + number + "++)";
            if (SayCopies && !found)
            {
                dataLoops.Remove(each);
                NamedLoop(loop, each, list, number, tests, depth);
                return true;
            }
            if (tests.Count == 0)
            {
                Embedded(head, loop.Statement, depth);
                return true;
            }
            // Each `Where` is asked as its element is reached, as C# asks it
            Line(depth, head);
            Line(depth, "{");
            foreach (var test in tests)
                Line(depth + 1, "if (" + Not(AskedOf(test, list + "[" + number + "]", depth + 1, Condition)) + ") continue;");
            if (loop.Statement is BlockSyntax block)
                Statements(block.Statements, depth + 1);
            else
                Statement(loop.Statement, depth + 1);
            Line(depth, "}");
            return true;
        }

        // The block a node is in, where a loop is over at its end: null where it goes on.
        static BlockSyntax LoopEnds(SyntaxNode node, SyntaxNode loop) =>
            node.FirstAncestorOrSelf<StatementSyntax>()?.Parent is BlockSyntax block && (block.Statements.Last() is ReturnStatementSyntax || block.Statements.Last() is BreakStatementSyntax && !block.AncestorsAndSelf().TakeWhile(a => a != loop).Any(a => IsLoop(a) || a is SwitchStatementSyntax)) ? block : null;

        // What a loop goes through: `slots`, also of `slots.Where(s => !s.empty)`, whose elements are the list's own,
        // each asked by the tests (given in order). Anything else is the loop's own expression.
        static ExpressionSyntax LoopedPlace(ForEachStatementSyntax loop, CachedModel m, List<LambdaExpressionSyntax> tests = null)
        {
            var found = new List<LambdaExpressionSyntax>();
            var at = Strip(loop.Expression);
            while (at is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax on && on.Name.Identifier.ValueText == "Where"
                   && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsLinq(method) && LambdaOf(call) is LambdaExpressionSyntax { ExpressionBody: not null } test && ParameterOf(test, m) != null)
            {
                found.Insert(0, test);
                at = Strip(on.Expression);
            }
            if (found.Count == 0 || !(at is IdentifierNameSyntax || at is MemberAccessExpressionSyntax || at is ElementAccessExpressionSyntax))
                return Strip(loop.Expression);
            tests?.AddRange(found);
            return at;
        }

        // ---- What is taken out, changed and put back ----

        // A list's element on the way to what a statement changes, or a local that names a place.
        sealed class DataStep
        {
            public ElementAccessExpressionSyntax Element;   // `list[i]`, as C# wrote it
            public ILocalSymbol Alias;                      // The local a place is named with
            public bool Each;                               // ...which is a loop's element
            public bool IsElement => Element != null || Each;
        }

        sealed class DataTake
        {
            public bool NumberKept; // What the statement runs changes a number the element is found by, which is kept from before it
            public readonly List<DataStep> Steps = new List<DataStep>();    // From what is written to where it is kept
            public readonly List<DataStep> Taken = new List<DataStep>();    // The elements taken out, the innermost first
            public List<ElementAccessExpressionSyntax> Again = new List<ElementAccessExpressionSyntax>(); // The other times the statement says the one taken out
            public ExpressionSyntax Target;
            public bool InPlace;                                           // Nothing is: Purr changes what is written where it is
            public string Refused;
            public SyntaxNode At;
        }

        readonly Dictionary<SyntaxNode, DataTake> dataPlans = new Dictionary<SyntaxNode, DataTake>();
        // The elements a statement being written has in locals, and what else it has worked out first
        readonly Dictionary<SyntaxNode, string> dataTaken = new Dictionary<SyntaxNode, string>();
        // The statements being written with their elements out
        readonly HashSet<SyntaxNode> dataTaking = new HashSet<SyntaxNode>();
        readonly Dictionary<SyntaxNode, HashSet<string>> dataNames = new Dictionary<SyntaxNode, HashSet<string>>();
        HashSet<string> dataOpen; // ...and those of the statement taken last, which its own block has

        // A struct of the game's or one of its data classes: what a list keeps whole.
        static bool IsElementValue(ITypeSymbol type) =>
            type is INamedTypeSymbol named && (IsDataClass(named) || named.TypeKind == TypeKind.Struct && named.DeclaringSyntaxReferences.Length > 0 && !IsGenerated(named) && named.SpecialType == SpecialType.None);

        // A list's, a map's or a set's own method that Purr runs on it where it is, in an element too. The others are
        // functions or loops the lowering writes, on a list in a local.
        static bool RunsInPlace(IMethodSymbol method)
        {
            var on = method.ContainingType;
            int given = method.Parameters.Length;
            return IsCollection(on, "List") ? method.Name is "Add" or "Insert" or "RemoveAt" or "Clear"
                : IsCollection(on, "Dictionary") ? method.Name is "Add" or "Clear" || method.Name == "Remove" && given == 1
                : IsCollection(on, "HashSet") ? method.Name is "Add" or "Remove" or "Clear"
                : IsQueue(on) ? method.Name is "Enqueue" or "Dequeue" or "Clear"
                : IsStack(on) && method.Name is "Push" or "Pop" or "Clear";
        }

        // Text, a list, or a value that holds one.
        static bool HoldsText(ITypeSymbol type, int depth = 0)
        {
            if (type == null || depth > 8)
                return false;
            if (type.SpecialType == SpecialType.System_String || IsShared(type))
                return true;
            return IsElementValue(type) && KeptIn((INamedTypeSymbol)type).Any(kept => HoldsText(kept, depth + 1));
        }

        // The elements of lists one write goes through, and the one that has to be taken out for it: the innermost,
        // where what changes it is a method, its own or one it is handed to (`whole`), and none for what Purr changes
        // where it is (`inPlace`). Null where it goes through no element, or changes a number of one in a list of its own.
        DataTake PlanOf(ExpressionSyntax target, bool whole, bool inPlace)
        {
            var plan = new DataTake { Target = target, InPlace = inPlace };
            bool needs = whole, inner = true, first = true, reference = false;
            void walk(ExpressionSyntax at, int depth)
            {
                foreach (var part in Chain(at))
                {
                    var type = model.GetTypeInfo(part).Type;
                    reference |= IsDataClass(type);
                    bool array = part is ElementAccessExpressionSyntax indexed && IsArray(indexed.Expression);
                    if (part is ElementAccessExpressionSyntax element && (array || IsCollection(model.GetTypeInfo(element.Expression).Type, "List") || IsCollection(model.GetTypeInfo(element.Expression).Type, "Dictionary")) && IsElementValue(type))
                    {
                        // An array's element is the element itself in C#, a struct's too (Lowerer.Arrays.cs)
                        reference |= array;
                        // A struct a list gives is a copy in C#, and what is changed of the copy is lost there: only
                        // what a class in it reaches is the one kept. No class met on the way here, so no step yet:
                        // the plan is none, the line is left as written, and purrc says it changes a copy
                        if (!reference)
                            return;
                        plan.Steps.Add(new DataStep { Element = element });
                        inner = first = false;
                        continue;
                    }
                    // A list kept in a dictionary or a list (`byRoom[id][0].count++`): out too, where what is written is in it
                    if (part is ElementAccessExpressionSyntax holder && (plan.Steps.Any(step => step.IsElement) || whole && inPlace && first) && IsShared(type) && model.GetTypeInfo(holder.Expression).Type is ITypeSymbol outer
                        && (IsArray(holder.Expression) || IsCollection(outer, "List") || IsCollection(outer, "Dictionary")))
                    {
                        plan.Steps.Add(new DataStep { Element = holder });
                        continue;
                    }
                    if (part is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && depth < 16)
                    {
                        if (dataLoops.TryGetValue(local, out var loop))
                        {
                            plan.Steps.Add(new DataStep { Alias = local, Each = true });
                            inner = first = false;
                            walk(loop.Source, depth + 1);
                            return;
                        }
                        if (dataAliases.TryGetValue(local, out var place))
                        {
                            plan.Steps.Add(new DataStep { Alias = local });
                            walk(place, depth + 1);
                            return;
                        }
                    }
                    if (inner && (first ? HoldsText(type) : IsShared(type)))
                        needs = true;
                    first = false;
                }
            }
            walk(target, 0);
            var elements = plan.Steps.Where(step => step.IsElement).ToList();
            if (elements.Count == 0 || !needs && elements.Count == 1)
                return null;
            if (!inPlace)
                plan.Taken.Add(elements[0]);
            return plan;
        }

        // What an expression changes of a list's elements that has to be taken out first: null where it changes all
        // it changes in place. A plan that can't be written says why (Refused).
        DataTake TakePlan(ExpressionSyntax e)
        {
            if (e == null || !AnyTaking(e))
                return null;
            if (dataPlans.TryGetValue(e, out var known))
                return known;
            var targets = new List<(ExpressionSyntax At, bool Whole, bool InPlace)>();
            switch (Strip(e))
            {
                case AssignmentExpressionSyntax a:
                    targets.Add((a.Left, false, true));
                    break;
                case PrefixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression):
                    targets.Add((u.Operand, false, true));
                    break;
                case PostfixUnaryExpressionSyntax u when u.IsKind(SyntaxKind.PostIncrementExpression) || u.IsKind(SyntaxKind.PostDecrementExpression):
                    targets.Add((u.Operand, false, true));
                    break;
            }
            foreach (var call in e.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<InvocationExpressionSyntax>())
            {
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                    continue;
                if (CalledWithin(call) is ExpressionSyntax on && Changes(method, on))
                    targets.Add((on, true, RunsInPlace(method)));
                foreach (var argument in call.ArgumentList.Arguments)
                    if (argument.RefKindKeyword.IsKind(SyntaxKind.RefKeyword) || DataArgumentChanged(argument) || CollectionArgumentChanged(argument))
                        targets.Add((argument.Expression, true, !MayAddKey(argument)));
            }
            DataTake found = null;
            foreach (var target in targets)
            {
                var plan = PlanOf(target.At, target.Whole, target.InPlace);
                if (plan == null)
                    continue;
                // `up ? room.Up() : room.Down()`: one element, out once for both
                if (found != null && plan.Refused == null && Covers(found, plan))
                    continue;
                if (found != null && !(found.InPlace && plan.InPlace) && !(found.Refused == null && Covers(plan, found)))
                {
                    found.Refused = $"This statement changes two list elements (`{Brief(found.Target)}` and `{Brief(target.At)}`). Split it into one statement for each.";
                    found.At = target.At;
                    break;
                }
                found = plan;
                if (plan.InPlace)
                    PlaceSound(e, plan);
                if (plan.Refused != null)
                    return dataPlans[e] = plan;
            }
            if (found != null && !found.InPlace && found.Refused == null)
            {
                found.Again = AgainIn(e, found);
                TakeSound(e, found);
            }
            if (SayCopies && found != null && found.Refused == null && (ElementMoves(e, found) || found.Taken.Any(step => !step.Each && !Calm(step.Element)))) // (Lowerer.Sharing.cs)
                found.Refused = "";
            return dataPlans[e] = found is { InPlace: true, Refused: null } || found != null && found.Taken.Any(step => !step.Each && IsGiven(step.Element)) ? null : found;
        }

        // Whether what `one` takes out is the element that `other` changes, and no element of a list in it.
        bool Covers(DataTake one, DataTake other)
        {
            // The element what is changed is in, and the local the code says it by
            static (ILocalSymbol Local, DataStep Step) of(DataTake plan) =>
                plan.Steps[0].IsElement ? (plan.Steps[0].Alias, plan.Steps[0])
                : plan.Steps.Count > 1 ? (plan.Steps[0].Alias, plan.Steps[1]) : (null, null);
            var (local, step) = of(one);
            var (otherLocal, otherStep) = of(other);
            return step != null && !one.InPlace && one.Taken.Count == 1 && one.Taken[0] == step
                && (local != null && Same(otherLocal, local) || step.Element != null && otherStep?.Element != null && SamePlace(step.Element, otherStep.Element));
        }

        // The other times a statement says the element it takes out: `rooms[i].Open()` of `rooms[i].Shut && rooms[i].Open()`.
        // None where it gives that place another one.
        List<ElementAccessExpressionSyntax> AgainIn(ExpressionSyntax e, DataTake plan)
        {
            var again = new List<ElementAccessExpressionSyntax>();
            if (plan.Taken.Count != 1 || !(plan.Taken[0].Element is ElementAccessExpressionSyntax taken))
                return again;
            foreach (var one in e.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<ElementAccessExpressionSyntax>())
                if (one != taken && SamePlace(one, taken))
                    again.Add(one);
            return Writes(e).Any(written => again.Contains(Strip(written))) ? new List<ElementAccessExpressionSyntax>() : again;
        }

        // Whether taking an element out and putting it back is nothing where it isn't there: a list's or an array's
        // place outside it is read as zero and written as nothing, where a dictionary would get the key.
        bool TakesNothing(DataTake plan) => plan.Taken.All(step => step.Each || plan.Steps[0].Alias != null
            || (IsArray(step.Element.Expression) || IsCollection(model.GetTypeInfo(step.Element.Expression).Type, "List"))
                && !step.Element.ArgumentList.DescendantNodes().Any(n => n.IsKind(SyntaxKind.DivideExpression) || n.IsKind(SyntaxKind.ModuloExpression)));

        // What has to hold for a statement to change what an element holds where it is: that the element is the one meant
        // when the change is made. C# finds it before the rest of the statement runs, Purr after the calls in it.
        void PlaceSound(ExpressionSyntax e, DataTake plan)
        {
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            foreach (var step in plan.Steps.Where(step => step.IsElement))
                PlaceSymbols(step.Each ? dataLoops[step.Alias].Source : step.Element, holders, counts, ref worked);
            if (IndexChanged(e, plan, counts))
                return;
            // `grids[Next()].cells[x, y]`, `bags[Next()].items[^1]`: the place is written again for its length
            if (worked != null && plan.Target.DescendantNodesAndSelf().Any(n => n is BracketedArgumentListSyntax { Arguments: { Count: > 1 } } || n.IsKind(SyntaxKind.IndexExpression)))
            {
                plan.Refused = $"Store the index in a local first: `int index = {worked};`";
                plan.At = worked;
                return;
            }
            // The method that's handed the place is purrc's to ask, which knows where it uses it
            var handed = plan.Target.Parent is ArgumentSyntax given && given.Parent.Parent is InvocationExpressionSyntax to ? to : null;
            var none = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var ran in DataEvents(e.Ancestors().OfType<MemberDeclarationSyntax>().First()))
                if (e.Span.Contains(ran.Node.Span) && ran.Node is ExpressionSyntax call && (ran.Reaches || ran.Calls != null) && !(ran.Calls == null && plan.Target.Span.Contains(call.Span))
                    && !(handed != null && call.Span.Contains(handed.Span))
                    && MayMove(ran, holders, counts, none, reachable: true))
                {
                    var whole = OutOfLambdas(call, e);
                    plan.Refused = $"`{Brief(whole)}` can move `{Brief(plan.Target)}` while this statement changes it. "
                        + (whole is InvocationExpressionSyntax ? $"Call `{(whole == call ? ran.Calls?.Name : null) ?? Brief(whole)}` in its own statement first, then use the result." : "Read it into a local first.");
                    plan.At = call;
                    return;
                }
        }

        // The number an element is at, changed by the statement that changes the element: said.
        bool IndexChanged(ExpressionSyntax e, DataTake plan, HashSet<ISymbol> counts)
        {
            foreach (var name in e.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                if (!plan.Target.Span.Contains(name.Span) && model.GetSymbolInfo(name).Symbol is ISymbol symbol && counts.Contains(symbol) && Writes(e).Any(written => Chain(written).First() == name))
                {
                    plan.Refused = $"This statement changes `{name}` and also uses it as an index. Change `{name}` in its own statement.";
                    plan.At = name;
                    return true;
                }
            return false;
        }

        // Whether anything in an expression could be an element taken out: an index, or a local that names a place.
        bool AnyTaking(ExpressionSyntax e) =>
            e.DescendantNodesAndSelf().Any(n => n is ElementAccessExpressionSyntax)
            || (dataAliases.Count > 0 || dataLoops.Count > 0) && e.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => model.GetSymbolInfo(id).Symbol is ILocalSymbol local && (dataAliases.ContainsKey(local) || dataLoops.ContainsKey(local)));

        // What has to hold for an element to be out of its list while a statement runs: nothing else in the statement
        // reads the list or can reach it, the element is the one meant when it is put back, and the change is made
        // whenever the statement runs (C# makes none under an `&&` that is false).
        void TakeSound(ExpressionSyntax e, DataTake plan)
        {
            var target = plan.Target;
            for (SyntaxNode at = target; at != e && at.Parent != null; at = at.Parent)
            {
                bool may = at.Parent is BinaryExpressionSyntax both && both.Right == at && (both.IsKind(SyntaxKind.LogicalAndExpression) || both.IsKind(SyntaxKind.LogicalOrExpression) || both.IsKind(SyntaxKind.CoalesceExpression)) && !TakesNothing(plan)
                    || at.Parent is ConditionalExpressionSyntax either && either.Condition != at && !TakesNothing(plan) || at.Parent is ConditionalAccessExpressionSyntax asked && asked.WhenNotNull == at;
                if (may)
                {
                    plan.Refused = $"`{Brief(target)}` can't be changed inside a condition. Use an `if`, and change it in the body.";
                    plan.At = target;
                    return;
                }
            }
            var outer = plan.Taken[plan.Taken.Count - 1];
            var list = outer.Each ? dataLoops[outer.Alias].Source : outer.Element.Expression;
            var holders = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            var counts = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            ArgumentSyntax worked = null;
            foreach (var step in plan.Taken)
                PlaceSymbols(step.Each ? dataLoops[step.Alias].Source : step.Element, holders, counts, ref worked);
            if (worked != null)
            {
                plan.Refused = $"Store the index in a local first: `int index = {worked};`";
                plan.At = worked;
                return;
            }
            var named = plan.Steps.Where(step => step.Alias != null).Select(step => (ISymbol)step.Alias).ToList();
            // The lists it is reached through: its own, and those that hold that one
            var lists = new HashSet<ISymbol>(plan.Steps.Where(step => step.IsElement)
                .Select(step => model.GetSymbolInfo(step.Each ? dataLoops[step.Alias].Source : step.Element.Expression).Symbol).Where(s => s != null), SymbolEqualityComparer.Default);
            if (IndexChanged(e, plan, counts))
                return;
            foreach (var name in e.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
            {
                if (target.Span.Contains(name.Span) || Counted(name) || plan.Again.Any(one => one.Span.Contains(name.Span)) || !(model.GetSymbolInfo(name).Symbol is ISymbol symbol))
                    continue; // (`i < foes.Count && foes[i].Hit(1)`: as many with one of them out)
                bool same = lists.Contains(symbol);
                if (!same && symbol is ILocalSymbol other && !named.Contains(other) && (dataAliases.ContainsKey(other) || dataLoops.ContainsKey(other)))
                {
                    var others = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                    ArgumentSyntax unused = null;
                    PlaceSymbols(name, others, new HashSet<ISymbol>(SymbolEqualityComparer.Default), ref unused);
                    same = lists.Any(others.Contains);
                }
                if (same)
                {
                    plan.Refused = $"This statement changes an element of `{list}` and reads `{Brief(name)}` from the same list. Read it into a local first.";
                    plan.At = name;
                    return;
                }
            }
            var held = new HashSet<ISymbol>(holders.Where(s => s is IFieldSymbol || s is IPropertySymbol), SymbolEqualityComparer.Default);
            var counting = new HashSet<ISymbol>(counts.Where(s => s is IFieldSymbol || s is IPropertySymbol), SymbolEqualityComparer.Default);
            // (A list the method was handed can be any its own class names too)
            var lent = holders.OfType<IParameterSymbol>().Any(p => IsShared(p.Type)) ? ((outer.Each ? outer.Alias.Type : model.GetTypeInfo(outer.Element).Type) as INamedTypeSymbol)?.OriginalDefinition : null;
            // The list named, the number of the element written; and any way to such a list, for one that was handed over
            bool renumbered(SyntaxNode n) => n is SimpleNameSyntax && !Counted(n) && model.GetSymbolInfo(n).Symbol is ISymbol named && counting.Contains(named)
                && Writes(n.Ancestors().First(a => a is StatementSyntax || a is ArrowExpressionClauseSyntax || a is MemberDeclarationSyntax)).Any(w => w.Span.Contains(n.Span));
            // `states[state].Tick(this)`, whose method goes to another state: the number is read once, before the call, as in C#
            bool plain = !plan.Taken.Where(step => !step.Each).SelectMany(step => step.Element.DescendantNodesAndSelf()).Any(n => n.IsKind(SyntaxKind.IndexExpression));
            bool touched(SyntaxNode n) => n is SimpleNameSyntax && !Counted(n) && model.GetSymbolInfo(n).Symbol is ISymbol named
                && (held.Contains(named) || counting.Contains(named) && (IsShared(model.GetTypeInfo(n).Type) || !plain && renumbered(n))
                    || lent != null && OtherWay(n, lent) && !(RootOf((ExpressionSyntax)n) is IParameterSymbol));
            foreach (var call in e.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>())
            {
                if (model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ReachesEntities(method)
                    && RunsThrough(method, touched, call) is SyntaxNode uses)
                {
                    plan.Refused = uses != call && call.Expression.Span.Contains(target.Span)
                        ? $"`{Brief(call)}` changes an element of `{list}` and also uses `{list}`, at `{Brief(uses.Ancestors().FirstOrDefault(s => s is ExpressionSyntax && (s.Parent is ExpressionStatementSyntax || s.Parent is ArrowExpressionClauseSyntax) || s is StatementSyntax && !(s is BlockSyntax)) ?? uses)}`. Do that after the call instead."
                        : $"`{Brief(call)}` can read `{list}` while this statement changes it. Call `{method.Name}` in its own statement first, then use the result.";
                    plan.At = call;
                    return;
                }
                plan.NumberKept |= model.GetSymbolInfo(call).Symbol is IMethodSymbol moves && ReachesEntities(moves) && RunsThrough(moves, renumbered, call) != null;
            }
            // (`units[at].Step() && units[at].Alive`, whose method moves `at`: another one the second time)
            if (plan.NumberKept && plan.Again.Count > 0)
            {
                plan.Refused = $"This statement changes `{Brief(plan.Taken[0].Element)}` and what finds it. Store the index in a local first.";
                plan.At = plan.Again[0];
            }
        }

        // A name for an element taken out that nothing around the statement has.
        string Unused(SyntaxNode at, string wanted, HashSet<string> taken)
        {
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            string name = wanted;
            // (nor a name a chain's loop has taken in the method: Lowerer.Linq.cs, `ChainName`)
            chainTaken.TryGetValue(member, out var chained);
            for (int n = 2; taken.Contains(name) || chained != null && chained.Contains(name) || member.DescendantTokens().Any(t => t.IsKind(SyntaxKind.IdentifierToken) && t.ValueText == name) || model.LookupSymbols(at.SpanStart, name: name).Length > 0; n++)
                name = wanted + n;
            taken.Add(name);
            return name;
        }

        // Writes the elements of a plan into locals, the outermost first, and has the statement name each by its
        // local: `back` is given the lines that put them back, and what is returned undoes the names. `braced`: the
        // lines are in a block of the statement's own, where a local that names the element lends its name.
        Action Take(DataTake plan, int depth, SyntaxNode at, bool braced, List<string> back)
        {
            // A name declared in the method's own lines is taken from there on; one in a block ends with the block
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            if (!dataNames.TryGetValue(member, out var kept))
                dataNames[member] = kept = new HashSet<string>();
            var names = braced ? new HashSet<string>(kept) : kept;
            dataOpen = names;
            var borrowed = new List<KeyValuePair<ISymbol, string>>();
            var nodes = new List<SyntaxNode>();
            void lend(ILocalSymbol local, string text)
            {
                borrowed.Add(new KeyValuePair<ISymbol, string>(local, borrows.TryGetValue(local, out var was) ? was : null));
                borrows[local] = text;
            }
            for (int i = plan.Steps.Count - 1; i >= 0; i--)
            {
                var step = plan.Steps[i];
                // A local that names a place names it as it is written where it is read (DataNamed), and so does an
                // element that stays in its list
                if (step.Alias != null && !step.Each || !plan.Taken.Contains(step))
                    continue;
                var numbers = new List<ExpressionSyntax>();
                if (plan.NumberKept && !step.Each)
                    foreach (var number in Chain(step.Element).OfType<ElementAccessExpressionSyntax>().SelectMany(e => e.ArgumentList.Arguments).Select(a => a.Expression).Where(n => !(n is LiteralExpressionSyntax)))
                    {
                        string index = Unused(at, "index", names);
                        Line(depth, "var " + index + " = " + Expression(number) + ";");
                        dataTaken[number] = index;
                        numbers.Add(number);
                    }
                string place = step.Each ? Listed(dataLoops[step.Alias].Source) + "[" + dataLoops[step.Alias].Number + "]" : Expression(step.Element);
                var named = step.Each ? step.Alias : i > 0 && plan.Steps[i - 1].Alias != null && !plan.Steps[i - 1].Each && dataAliases[plan.Steps[i - 1].Alias] == step.Element ? plan.Steps[i - 1].Alias : null;
                string name = braced && named != null && names.Add(named.Name) ? named.Name : Unused(at, "taken", names);
                foreach (var number in numbers)
                    dataTaken.Remove(number);
                Line(depth, "mut var " + name + " = " + place + ";");
                back.Insert(0, (step.Each ? null : KeyHeld(at, step.Element, named)) + place + " = " + name + ";");
                if (step.Each)
                {
                    lend(step.Alias, name);
                }
                else
                {
                    foreach (var said in plan.Again.Prepend(step.Element))
                    {
                        dataTaken[said] = name;
                        nodes.Add(said);
                    }
                }
            }
            return () =>
            {
                for (int i = borrowed.Count - 1; i >= 0; i--)
                {
                    if (borrowed[i].Value == null)
                        borrows.Remove(borrowed[i].Key);
                    else
                        borrows[borrowed[i].Key] = borrowed[i].Value;
                }
                foreach (var node in nodes)
                    dataTaken.Remove(node);
            };
        }

        // The expression of a statement that may change an element: its own, what a local is declared with, what is
        // returned, an `if`'s test.
        static ExpressionSyntax TakenIn(StatementSyntax s) => s switch
        {
            ExpressionStatementSyntax e => e.Expression,
            LocalDeclarationStatementSyntax d when d.Declaration.Variables.Count == 1 => d.Declaration.Variables[0].Initializer?.Value,
            ReturnStatementSyntax r => r.Expression,
            IfStatementSyntax i => i.Condition,
            WhileStatementSyntax w => w.Condition,
            ForStatementSyntax f => f.Condition,
            _ => null,
        };

        // Whether a statement is written with an element taken out: more than a line.
        bool DataTakes(StatementSyntax s) => AnyKept() && !dataTaking.Contains(s) && TakePlan(TakenIn(s)) != null && !Elsewhere(TakenIn(s));

        // Whether a statement declares a local the ones after it may read: `out int dealt`.
        static bool NamesOut(StatementSyntax s) => s.Under<DeclarationExpressionSyntax>().Any(d => !(d.Designation is DiscardDesignationSyntax));

        // What changes another entity's is written in the Edit that changes it, and its element taken out there.
        bool Elsewhere(ExpressionSyntax e) => code != null && IsReferenceWrite(e);

        // A statement that changes a list's element in a way Purr makes of the whole element: the element in a local,
        // the statement on the local, the local back in its place. False for any other statement.
        bool DataStatement(StatementSyntax s, int depth)
        {
            if (!AnyKept() || dataTaking.Contains(s) || !(TakenIn(s) is ExpressionSyntax within) || !(TakePlan(within) is DataTake plan) || Elsewhere(within))
                return false;
            if (plan.Refused != null && SayCopies)
                return false;
            if (plan.Refused != null)
            {
                RefuseAt(plan.At, "PCS0536", plan.Refused);
                return true;
            }
            var back = new List<string>();
            dataTaking.Add(s);
            dataTaking.Add(within);
            try
            {
                switch (s)
                {
                    case ExpressionStatementSyntax _ when !NamesOut(s):
                    {
                        Line(depth, "{");
                        var undo = Take(plan, depth + 1, s, true, back);
                        Statement(s, depth + 1);
                        foreach (var line in back)
                            Line(depth + 1, line);
                        undo();
                        Line(depth, "}");
                        return true;
                    }
                    // The local outlives the statement (`units[0].Hurt(3, out int dealt);` too): the element's local has a name
                    // of the method's own
                    case ExpressionStatementSyntax _:
                    case LocalDeclarationStatementSyntax _:
                    {
                        var undo = Take(plan, depth, s, false, back);
                        Statement(s, depth);
                        foreach (var line in back)
                            Line(depth, line);
                        undo();
                        return true;
                    }
                    // What is tested or returned is worked out first, and the element is back before anything else runs
                    case IfStatementSyntax i when !(i.Parent is ElseClauseSyntax):
                    case ReturnStatementSyntax r when !sortComparison && !Fails(r.Expression):
                        WorkedOut(plan, within, s, s is IfStatementSyntax ? "tested" : "given", depth, inner => Statement(s, inner));
                        return true;
                }
                if (SayCopies)
                    return false;
                RefuseAt(plan.Target, "PCS0536", $"Move the change to `{Brief(plan.Target)}` to its own statement, then use the result here.");
                return true;
            }
            finally
            {
                dataTaking.Remove(s);
                dataTaking.Remove(within);
            }
        }

        // `return Fail(error);`, which gives no value
        bool Fails(ExpressionSyntax given) =>
            Strip(given) is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "Fail" } method && IsPurrApi(method);

        // The value of an expression that changes an element, in a local of a block that has the element back in its
        // place before `rest` is written, where the expression is that local.
        void WorkedOut(DataTake plan, ExpressionSyntax within, SyntaxNode at, string wanted, int depth, Action<int> rest)
        {
            var back = new List<string>();
            // What an `if` declares (`if (!grid.TryGetValue(rooms[0].Up(), out int next)) return;`) outlives it: no block
            bool braced = !(at is IfStatementSyntax && within.Under<SingleVariableDesignationSyntax>().Any());
            if (braced)
                Line(depth, "{");
            else
                depth--;
            var undo = Take(plan, depth + 1, at, braced, back);
            var names = dataOpen;
            var first = new List<string>();
            string value = WithAhead(within, first, () => Expression(within));
            foreach (var read in first)
                Line(depth + 1, read);
            // What an `if` runs is written in the block these are in, so nothing taken out there has their names
            var kept = dataNames[at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First()];
            string name = Unused(at, wanted, names);
            var held = names.Where(n => !kept.Contains(n)).ToList();
            kept.UnionWith(held);
            Line(depth + 1, "var " + name + " = " + value + ";");
            foreach (var line in back)
                Line(depth + 1, line);
            undo();
            dataTaken[within] = name;
            try
            {
                rest(depth + 1);
            }
            finally
            {
                dataTaken.Remove(within);
                kept.ExceptWith(held);
            }
            if (braced)
                Line(depth, "}");
        }

        // `int Fire() => guns[at].Fire();`, as `return guns[at].Fire();` is
        bool DataReturned(ExpressionSyntax given, int depth)
        {
            if (!AnyKept() || dataTaking.Contains(given) || Elsewhere(given) || Fails(given) || !(TakePlan(given) is DataTake plan))
                return false;
            if (plan.Refused != null && SayCopies)
                return false;
            if (plan.Refused != null)
            {
                RefuseAt(plan.At, "PCS0536", plan.Refused);
                return true;
            }
            dataTaking.Add(given);
            try
            {
                WorkedOut(plan, given, given, "given", depth, inner => ExpressionWritten(given, true, inner));
            }
            finally
            {
                dataTaking.Remove(given);
            }
            return true;
        }

        // `int a = guns[0].Fire(), b = guns[1].Fire();`: what each is given, one after the other. What puts the element
        // back, for after the local's line, or null where nothing is taken out for this one.
        Action DataGiven(VariableDeclaratorSyntax v, int depth)
        {
            if (!AnyKept() || !(v.Initializer?.Value is ExpressionSyntax given) || dataTaking.Contains(given) || Elsewhere(given) || !(TakePlan(given) is DataTake plan))
                return null;
            if (plan.Refused != null && SayCopies)
                return null;
            if (plan.Refused != null)
            {
                RefuseAt(plan.At, "PCS0536", plan.Refused);
                return null;
            }
            var back = new List<string>();
            dataTaking.Add(given);
            var undo = Take(plan, depth, v, false, back);
            return () =>
            {
                foreach (var line in back)
                    Line(depth, line);
                undo();
                dataTaking.Remove(given);
            };
        }

        // An `else if`'s test is made only where the tests before it failed: nothing is taken out for it.
        void DataElse(IfStatementSyntax test)
        {
            if (!SayCopies && AnyKept() && TakePlan(test.Condition) is DataTake plan)
                RefuseAt(plan.At ?? plan.Target, "PCS0536", $"`{Brief(plan.Target)}` can't be changed in an `else if` condition. Use `else {{ if (...) }}` instead.");
        }

        // The same for an expression that is a statement with no statement of C#'s around it: a lambda's, a method's
        // written with `=>`.
        bool TakenOut(ExpressionSyntax e, int depth)
        {
            if (!AnyKept() || dataTaking.Contains(e) || Elsewhere(e) || !(TakePlan(e) is DataTake plan))
                return false;
            if (plan.Refused != null && SayCopies)
                return false;
            if (plan.Refused != null)
            {
                RefuseAt(plan.At, "PCS0536", plan.Refused);
                return true;
            }
            var back = new List<string>();
            Line(depth, "{");
            var undo = Take(plan, depth + 1, e, true, back);
            dataTaking.Add(e);
            try
            {
                ExpressionStatement(e, depth + 1);
            }
            finally
            {
                dataTaking.Remove(e);
            }
            foreach (var line in back)
                Line(depth + 1, line);
            undo();
            Line(depth, "}");
            return true;
        }

        // ---- A method that changes what it is handed ----

        HashSet<string> dataHanding;
        readonly Dictionary<ArgumentSyntax, bool> dataArguments = new Dictionary<ArgumentSyntax, bool>();
        readonly Dictionary<ISymbol, bool> dataParameters = new Dictionary<ISymbol, bool>(SymbolEqualityComparer.Default);

        // The game's methods that take a data class, found by what they declare: nothing in them is bound
        List<(MethodDeclarationSyntax Syntax, IMethodSymbol Method)> dataTakers;
        List<(MethodDeclarationSyntax Syntax, IMethodSymbol Method)> DataTakers()
        {
            if (dataTakers == null && basis != null)
                dataTakers = basis.DataTakers();
            if (dataTakers == null)
            {
                dataTakers = new List<(MethodDeclarationSyntax, IMethodSymbol)>();
                foreach (var tree in GameTrees())
                {
                    var m = ModelOf(tree);
                    foreach (var declared in tree.Declared<MethodDeclarationSyntax>())
                        if (declared.ParameterList.Parameters.Count > 0 && m.GetDeclaredSymbol(declared) is IMethodSymbol method && method.Parameters.Any(p => p.RefKind == RefKind.None && IsDataClass(p.Type)))
                            dataTakers.Add((declared, method));
                }
            }
            return dataTakers;
        }

        // An argument that a method of the game's changes through its parameter: a write of the place handed. An
        // argument of a method called by no such name is asked nothing.
        bool DataArgumentChanged(ArgumentSyntax argument)
        {
            if (!argument.RefKindKeyword.IsKind(SyntaxKind.None) || !(argument.Parent?.Parent is InvocationExpressionSyntax))
                return false;
            if (CodeArgumentChanged(argument))
                return true;
            dataHanding ??= new HashSet<string>(DataTakers().Select(taker => taker.Method.Name)
                .Concat(GameTrees().SelectMany(tree => tree.All<LocalFunctionStatementSyntax>()).Where(f => f.ParameterList.Parameters.Count > 0).Select(f => f.Identifier.ValueText)), StringComparer.Ordinal);
            if (dataHanding.Count == 0 || CalledName((InvocationExpressionSyntax)argument.Parent.Parent) is string called && !dataHanding.Contains(called))
                return false;
            if (dataArguments.TryGetValue(argument, out var known))
                return known;
            var saved = model;
            model = ModelOf(argument);
            try
            {
                return dataArguments[argument] = DataParameterChanged(ParameterOf(argument));
            }
            finally
            {
                model = saved;
            }
        }

        // Whether a method changes the data it is handed through a parameter: C# changes the caller's object, so
        // the parameter is `mut`, and the caller hands the place.
        bool DataParameterChanged(IParameterSymbol parameter)
        {
            if (parameter == null || parameter.RefKind != RefKind.None || !IsDataClass(parameter.Type))
                return false;
            parameter = parameter.OriginalDefinition;
            if (dataParameters.TryGetValue(parameter, out var known))
                return known;
            dataParameters[parameter] = false;
            // A closed hierarchy's slot and its bodies take one thing: `mut` where any changes it (Lowerer.Values.Hierarchy.cs)
            if (FamilyParameters(parameter) is List<IParameterSymbol> together && together.Count > 1)
            {
                foreach (var q in together)
                    dataParameters[q] = false;
                bool any = together.Any(q => DataParameterChangedAlone(q));
                foreach (var q in together)
                    dataParameters[q] = any;
                return any;
            }
            return dataParameters[parameter] = DataParameterChangedAlone(parameter);
        }

        bool DataParameterChangedAlone(IParameterSymbol parameter)
        {
            if (!(parameter.ContainingSymbol is IMethodSymbol owner) || !(ChangingBody(owner) is SyntaxNode syntax) || syntax is ConstructorDeclarationSyntax)
                return false;
            var saved = model;
            model = ModelOf(syntax);
            try
            {
                // Through the parameter: a field of it written, a list in it changed, itself handed on to a method
                // that changes it. The parameter given another object changes nothing of the caller's.
                bool through(ExpressionSyntax at) => Same(RootOf(at)?.OriginalDefinition, parameter);
                return Writes(syntax).Any(target => (!(Strip(target) is IdentifierNameSyntax) || IsHanded(target)) && through(target))
                    || syntax.Under<InvocationExpressionSyntax>().Any(call => CalledWithin(call) is ExpressionSyntax on
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && Changes(method, on) && through(on));
            }
            finally
            {
                model = saved;
            }
        }

        // The parameter an argument is handed to, as its method declares it.
        IParameterSymbol ParameterOf(ArgumentSyntax argument)
        {
            if (!(argument.Parent?.Parent is ExpressionSyntax call) || !(call is InvocationExpressionSyntax || call is BaseObjectCreationExpressionSyntax) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var found = ParameterOf(argument, method);
            if (found == null)
                return null;
            return (method.ReducedFrom ?? method).OriginalDefinition.Parameters.FirstOrDefault(p => p.Name == found.Name);
        }

        // A list a method only reads is a copy of its caller's: one that something else may change an element of before the
        // method reads it there is refused at that line, as for an object it is handed.
        void ListParameters(SyntaxNode body, IMethodSymbol method)
        {
            foreach (var p in method.Parameters.Where(p => p.RefKind == RefKind.None && !CollectionParameterChanged(p)))
            {
                var type = PickedOf(p.Type) ?? (IsCollection(p.Type, "Dictionary") && ((INamedTypeSymbol)p.Type).TypeArguments[1] is INamedTypeSymbol kept && IsChanged(kept) ? kept.OriginalDefinition : null);
                if (type == null)
                    continue;
                var changes = DataEvents(body).Where(e => MayChange(e, type)).ToList();
                if (changes.Count == 0)
                    continue;
                foreach (var read in body.Under<ExpressionSyntax>().Where(e => ReadsOf(e, p)))
                    if (changes.FirstOrDefault(e => MayComeBefore(e.Node, null, read) && (!(read is MemberAccessExpressionSyntax field) || ChangesRead(e, new[] { model.GetSymbolInfo(field).Symbol.OriginalDefinition }, model.GetTypeInfo(field).Type))) is DataEvent before)
                    {
                        RefuseAt(read, "PCS0536", $"`{Brief(before.Node)}` may change what is in `{p.Name}` before this line reads it, and `{p.Name}` is a copy in simulated code. Read what you need from it first, or read the stored list here instead.");
                        break;
                    }
            }
        }

        // Whether an expression reads the elements of the list a parameter holds: a field of one, or, as a whole, what is
        // handed on or asked of it.
        bool ReadsOf(ExpressionSyntax e, IParameterSymbol p)
        {
            if (e is MemberAccessExpressionSyntax field)
                return model.GetSymbolInfo(field).Symbol is IFieldSymbol or IPropertySymbol && IsDataClass(model.GetTypeInfo(field.Expression).Type) && Same(RootOf(field.Expression)?.OriginalDefinition, p.OriginalDefinition);
            if (!(e is IdentifierNameSyntax || e is ElementAccessExpressionSyntax) || e.Parent is MemberAccessExpressionSyntax named && named.Name == e || !HoldsChanged(model.GetTypeInfo(e).Type))
                return false;
            return (e.Parent is ArgumentSyntax { Parent: ArgumentListSyntax _ } || e.Parent is MemberAccessExpressionSyntax { Parent: InvocationExpressionSyntax _ } on && on.Expression == e) && Same(RootOf(e)?.OriginalDefinition, p.OriginalDefinition);
        }

        // What a method that is handed a changed class may do with it, said once where the method is written. One
        // that changes it has no other way to the class: C# would change the one object through both, and here each
        // is a value of its own. One that only reads it reads it before anything else changes one.
        void DataParameters(SyntaxNode body, IMethodSymbol method)
        {
            var handed = method.Parameters.Where(p => p.RefKind == RefKind.None && IsChanged(p.Type)).ToList();
            if (handed.Count == 0)
                return;
            var events = DataEvents(body);
            foreach (var p in handed)
            {
                var type = ((INamedTypeSymbol)p.Type).OriginalDefinition;
                string index = $"`{method.Name}(List<{type.Name}> list, int index)`";
                if (ParameterStored(p) != null) // (Nobody else has it: Lowerer.Data.Handed.cs)
                    continue;
                if (DataParameterChanged(p))
                {
                    var same = method.Parameters.FirstOrDefault(q => !Same(q, p) && DataIn(q.Type).Any(other => Related(type, other)));
                    if (same != null)
                    {
                        RefuseAt(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0536", $"`{p.Name}` and `{same.Name}` could be the same object, and `{method.Name}` changes one of them. Pass only the values it needs from `{same.Name}`, or pass an index: {index}.");
                        continue;
                    }
                    if (!method.IsStatic && method.ContainingType is INamedTypeSymbol self && IsDataClass(self) && Related(type, self.OriginalDefinition))
                    {
                        var part = self.OriginalDefinition;
                        RefuseAt(p.DeclaringSyntaxReferences[0].GetSyntax(), "PCS0536", !WithinData(part, type)
                            ? $"`{method.Name}` changes `{p.Name}`, and a `{type.Name}` can hold the `{part.Name}` it's called on. Move it to `{type.Name}` with an index: `{method.Name}{part.Name}(int index)`."
                            : $"`{method.Name}` changes `{p.Name}`, which could be the object it's called on. Make it a static method, or pass an index: {index}.");
                        continue;
                    }
                    // (A method that has no way to one but what it is handed changes this one alone: `void Hit(Unit u) { Hurt(u, 1); }`)
                    var reaches = events.FirstOrDefault(e => e.Reaches && !(e.Calls != null && RunsThrough(e.Calls, n => OtherWay(n, type) && !(RootOf((ExpressionSyntax)n) is IParameterSymbol), e.Node) == null));
                    if (reaches != null)
                    {
                        RefuseAt(reaches.Node, "PCS0536", $"`{Brief(reaches.Node)}` could change `{p.Name}` while `{method.Name}` is changing it. Move it before or after the call to `{method.Name}`.");
                        continue;
                    }
                    // Any other way to one: a field of the class it is in, a local of another place
                    var other = body.Under<ExpressionSyntax>().FirstOrDefault(e => OtherWay(e, type) && !Same(ElementRoot(e)?.OriginalDefinition, p.OriginalDefinition));
                    if (other != null)
                        RefuseAt(other, "PCS0536", $"`{Brief(other)}` could be the same object as `{p.Name}`, which `{method.Name}` changes. Make `{method.Name}` a method of `{type.Name}`, or pass an index: {index}.");
                    continue;
                }
                var others = events.Where(e => e.Reaches || (e.Calls != null ? MayChange(e, type) : !Same(e.Root?.OriginalDefinition, p.OriginalDefinition) && e.Of.Any(changed => WithinData(type, changed)))).ToList();
                if (others.Count == 0)
                    continue;
                foreach (var use in body.Under<IdentifierNameSyntax>().Where(id => id.Identifier.ValueText == p.Name && Same(model.GetSymbolInfo(id).Symbol, p)))
                {
                    var before = others.FirstOrDefault(e => MayComeBefore(e.Node, null, use));
                    if (before == null)
                        continue;
                    RefuseAt(use, "PCS0536", $"`{Brief(before.Node)}` may change `{p.Name}` before this line reads it. Read the values you need into locals first.");
                    break;
                }
            }
        }

        // ---- One object in two places (PCS0534) ----

        // What a method does with the data classes code changes, read before the method is written: what would make
        // one object two values is said here, where the line is.
        void DataBody(SyntaxNode body)
        {
            if (!AnyData())
                return;
            StudyData();
            if (dataChangedDirect.Count == 0)
                return;
            if (model.GetDeclaredSymbol(body) is IMethodSymbol method)
            {
                DataParameters(body, method);
                ListParameters(body, method);
                DataReplaced(body, method); // (Lowerer.Data.Replaced.cs)
            }
            foreach (var within in body.Under<LocalFunctionStatementSyntax>())
                if (model.GetDeclaredSymbol(within) is IMethodSymbol local)
                {
                    DataParameters(within, local);
                    ListParameters(within, local);
                }
            PickRefused(body);
            CopiesRefused(body); // (Lowerer.Data.Copies.cs)
            // What a loop over a dictionary or a TryGetValue names can't be: its names say no more of it
            var said = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            foreach (var node in body.DescendantNodes().Where(n => (n is CommonForEachStatementSyntax || n is InvocationExpressionSyntax) && MapRefused(n)))
                said.UnionWith((node is CommonForEachStatementSyntax over ? over is ForEachVariableStatementSyntax several ? several.Variable : null : (SyntaxNode)((InvocationExpressionSyntax)node).ArgumentList)?.DescendantNodesAndSelf().OfType<SingleVariableDesignationSyntax>().Select(n => model.GetDeclaredSymbol(n)) ?? Enumerable.Empty<ISymbol>());
            foreach (var node in body.DescendantNodes())
            {
                switch (node)
                {
                    case AssignmentExpressionSyntax a when said.Count > 0 && (said.Contains(model.GetSymbolInfo(a.Left).Symbol) || said.Contains(model.GetSymbolInfo(a.Right).Symbol)):
                    case SingleVariableDesignationSyntax named0 when said.Contains(model.GetDeclaredSymbol(named0)):
                        break;
                    case AssignmentExpressionSyntax a when a.IsKind(SyntaxKind.SimpleAssignmentExpression):
                        if (a.Parent is InitializerExpressionSyntax made && SetsMember(a))
                            DataStored(a.Right, "the new `" + (model.GetTypeInfo(made.Parent).Type?.Name ?? "value") + "`");
                        else
                            DataAssigned(a);
                        break;
                    case InitializerExpressionSyntax list when list.IsKind(SyntaxKind.CollectionInitializerExpression) || list.IsKind(SyntaxKind.ArrayInitializerExpression):
                        foreach (var element in list.Expressions)
                            DataStored(element, list.IsKind(SyntaxKind.ArrayInitializerExpression) ? "the new array" : "the new list");
                        break;
                    case InvocationExpressionSyntax call when model.GetSymbolInfo(call).Symbol is IMethodSymbol called:
                        DataStoredBy(call, called);
                        foreach (var argument in call.ArgumentList.Arguments)
                            DataHanded(argument, called);
                        foreach (var argument in call.ArgumentList.Arguments)
                            if (called.DeclaringSyntaxReferences.Length > 0 && IsSpread(argument, called, model))
                                DataStored(argument.Expression, "the new array");
                            else if (DataArgumentChanged(argument) && !IsPlace(Strip(argument.Expression)))
                                RefuseAt(argument, "PCS0536", $"`{called.Name}` changes its argument, so store it in a local first: `var made = {Brief(argument.Expression)};`");
                        break;
                    // `new Slot(item)`, of a constructor that keeps what it is handed (Lowerer.Data.Handed.cs)
                    case BaseObjectCreationExpressionSyntax built when built.ArgumentList?.Arguments.Count > 0 && model.GetSymbolInfo(built).Symbol is IMethodSymbol constructor && constructor.DeclaringSyntaxReferences.Length > 0:
                        foreach (var argument in built.ArgumentList.Arguments)
                            DataHanded(argument, constructor);
                        break;
                    case BaseObjectCreationExpressionSyntax copy when copy.ArgumentList?.Arguments.Count == 1 && model.GetTypeInfo(copy).Type is ITypeSymbol copied && IsShared(copied) && HoldsChanged(copied)
                        && model.GetTypeInfo(copy.ArgumentList.Arguments[0].Expression).Type is ITypeSymbol from && IsShared(from) && !HandedOver(copy) && !ReadsCopy(copy):
                    {
                        string name = DataIn(copied).First(IsChanged).Name;
                        RefuseAt(copy, "PCS0534", $"Both lists would share the same `{name}` objects, which isn't supported in simulated code. Store indexes (`List<int>`), or create new `{name}` objects.");
                        break;
                    }
                    case ReturnStatementSyntax r when r.Expression != null:
                        DataReturned(r.Expression);
                        break;
                    // (`void Begin() => state = new Idle();` gives nothing back)
                    case ArrowExpressionClauseSyntax arrow when arrow.Parent == body && !(model.GetDeclaredSymbol(body) is IMethodSymbol { ReturnsVoid: true }):
                        DataReturned(arrow.Expression);
                        break;
                    case SingleVariableDesignationSyntax named when model.GetDeclaredSymbol(named) is ILocalSymbol local && IsChanged(local.Type) && !IsTakenOut(local):
                        RefuseAt(named, "PCS0536", $"`{local.Name}` would be a copy: a change to it, or to the one it's of, wouldn't show in the other. Find its index, then use `{local.Type.Name} {local.Name} = list[index];`.");
                        break;
                }
            }
        }

        // `place = value;` of a changed class.
        void DataAssigned(AssignmentExpressionSyntax a)
        {
            var type = model.GetTypeInfo(a.Left).Type;
            if (type == null || !HoldsChanged(type))
                return;
            var left = Strip(a.Left);
            if (left is TupleExpressionSyntax into && Strip(a.Right) is TupleExpressionSyntax from)
            {
                DataTuple(into, from);
                return;
            }
            if (OfItself(left, a.Right)) // (Lowerer.Data.Moved.cs)
                return;
            var symbol = model.GetSymbolInfo(left).Symbol;
            if (left is IdentifierNameSyntax && symbol is ILocalSymbol local)
            {
                // A list's local given another list is PCS0400's
                if (!IsChanged(type) || FoundList(local, model) != null) // (Lowerer.Data.Found.cs)
                    return;
                var bound = BoundTo(local);
                RefuseAt(a, "PCS0534", bound == null || IsNull(bound)
                    ? $"Initialize `{local.Name}` where you declare it: `{type.Name} {local.Name} = {a.Right};`. Or store the index and use `list[index]`."
                    : IsMade(a.Right) && FoundCall(bound) is FoundSearch search
                    ? $"Store the new `{type.Name}` in the same block, so that `{local.Name}` is the one in the list: `{search.List}.Add({local.Name});`"
                    : IsMade(bound)
                    ? $"`{local.Name}` can't be reassigned to another `{type.Name}`. Use a new local: `var next = {a.Right};`"
                    : $"`{local.Name}` already refers to `{bound}` and can't be reassigned. Use a new local: `{type.Name} other = {a.Right};`");
                return;
            }
            // A parameter given another is PCS0015's
            if (left is IdentifierNameSyntax && symbol is IParameterSymbol)
                return;
            DataStored(a.Right, "`" + a.Left + "`");
        }

        // A value of a changed class stored: a field or an element assigned, a list's Add, what a new value is made
        // with. It has to be one nobody else holds: made here, and not used again after.
        void DataStored(ExpressionSyntax value, string where)
        {
            var type = model.GetTypeInfo(value).Type;
            if (type == null || !HoldsChanged(type) || IsNull(value))
                return;
            value = Strip(value);
            string name = DataIn(type).First(IsChanged).Name;
            if (IsMade(value) || HandedOver(value) || GivesNew(value))
                return;
            if (OwnedLocal(value) is ISymbol made)
            {
                // The place's own from here on: a later use of the local would be of a copy
                var id = (IdentifierNameSyntax)value;
                var scope = id.Ancestors().OfType<MemberDeclarationSyntax>().First();
                var from = (SyntaxNode)id.Ancestors().OfType<StatementSyntax>().FirstOrDefault() ?? id;
                var declared = made.DeclaringSyntaxReferences[0].GetSyntax();
                var round = from.Ancestors().FirstOrDefault(loop => IsLoop(loop) && !loop.Span.Contains(declared.Span));
                if (round == null && PerElement(id, declared))
                {
                    RefuseAt(value, "PCS0534", $"Each element stores the same `{made.Name}` in {where}. Create one for each: `new {name} {{ ... }}`.");
                    return;
                }
                if (round != null && LoopEnds(from, round) == null)
                {
                    RefuseAt(value, "PCS0534", $"Each loop iteration stores the same `{made.Name}` in {where}. " + (made is IParameterSymbol ? $"Create a new `{name}` for each." : $"Create it inside the loop: `var {made.Name} = new ...;`"));
                    return;
                }
                bool same(IdentifierNameSyntax use) => model.GetSymbolInfo(use).Symbol is ISymbol named && (named is ILocalSymbol || named is IParameterSymbol) && (Same(named, made) || Same(OwnedLocal(use), made));
                var later = UsedAfterStored(id, made);
                if (later != null)
                    RefuseAt(later, "PCS0534", model.GetSymbolInfo(later).Symbol is ILocalSymbol part && IsPartOf(part, made)
                        ? $"`{part.Name}` is in `{made.Name}`, which was stored in {where} on line {id.GetLocation().GetLineSpan().StartLinePosition.Line + 1}. Simulated code would have a copy in `{part.Name}`. Finish using it before that line, or use the stored one."
                        : $"`{later.Identifier.ValueText}` was already stored in {where} on line {id.GetLocation().GetLineSpan().StartLinePosition.Line + 1}. Set its fields before storing it, or change the stored one.");
                else if (from.Under<IdentifierNameSyntax>().Count(use => same(use) && (use == id || !ReadOnly(use))) > 1 && dataSaid.Add(from))
                    RefuseAt(value, "PCS0534", $"`{made.Name}` is stored twice in this statement. Create a separate `{name}` for each place.");
                return;
            }
            if (!IsDataClass(type))
            {
                RefuseAt(value, "PCS0534", $"This would store the same `{name}` objects in {where} and `{Brief(value)}`. {MoveHint(value)}Store indexes (`List<int>`), or create new ones: `new {name} {{ ... }}`.");
                return;
            }
            RefuseAt(value, "PCS0534", $"`{Brief(value)}` is already stored elsewhere, so it can't also go in {where}. {MoveHint(value)}Store its index, or create a new one: `new {name} {{ ... }}`.");
        }

        // The first use of an object made here after it is stored that would be of a copy: one only read while no line
        // can have changed the stored one reads what it would read there.
        IdentifierNameSyntax UsedAfterStored(IdentifierNameSyntax id, ISymbol made)
        {
            var scope = id.Ancestors().OfType<MemberDeclarationSyntax>().First();
            var from = (SyntaxNode)id.Ancestors().OfType<StatementSyntax>().FirstOrDefault() ?? id;
            var after = scope.Under<IdentifierNameSyntax>().Where(use => use.SpanStart > from.Span.End && model.GetSymbolInfo(use).Symbol is ISymbol named && (named is ILocalSymbol || named is IParameterSymbol) && (Same(named, made) || Same(OwnedLocal(use), made)) && !RunsApart(from, use) && !AskedApart(from, use)).ToList();
            var type = (made as ILocalSymbol)?.Type ?? ((IParameterSymbol)made).Type;
            // (The method it is handed to may change the one it stored)
            if (after.Count > 0 && id.Parent is ArgumentSyntax { Parent: ArgumentListSyntax { Parent: InvocationExpressionSyntax call } } argument && ParameterStored(ParameterOf(argument)) != null
                && (RunsOf(model.GetSymbolInfo(call).Symbol as IMethodSymbol) is not DataEvent runs || runs.Of.Any(changed => WithinData(((INamedTypeSymbol)type).OriginalDefinition, changed))))
                return after[0];
            var events = after.Count == 0 || !IsDataClass(type) ? null : DataEvents(scope).Where(e => MayChange(e, ((INamedTypeSymbol)type).OriginalDefinition) && !e.Node.Span.Contains(from.Span) && !from.Span.Contains(e.Node.Span)).ToList();
            return after.FirstOrDefault(use => events == null || !ReadOnly(use) || events.Any(e => MayComeBefore(e.Node, from, use)))
                // ...and one that names a part of it: `var lead = team.lead; teams.Add(team); lead.hp--;`
                ?? scope.Under<IdentifierNameSyntax>().FirstOrDefault(use => use.SpanStart > from.Span.End && model.GetSymbolInfo(use).Symbol is ILocalSymbol part && IsPartOf(part, made) && !RunsApart(from, use)
                    && (!ReadOnly(use) || DataEvents(scope).Any(e => MayChange(e, ((INamedTypeSymbol)part.Type).OriginalDefinition) && !e.Node.Span.Contains(from.Span) && MayComeBefore(e.Node, from, use))));
        }

        // Whether a local names an object in what `made` is: `var lead = team.lead;`, `var first = dead[0];`
        bool IsPartOf(ILocalSymbol part, ISymbol made) =>
            IsChanged(part.Type) && BoundTo(part) is ExpressionSyntax bound && !(Strip(bound) is IdentifierNameSyntax) && IsPlace(bound) && !IsTakenOut(part) && Same(RootOf(bound), made);

        // Whether a name is only read for a value of it: `made.id`, `made.name.Length`, no list or object of it handed on.
        bool ReadOnly(IdentifierNameSyntax use)
        {
            ExpressionSyntax at = use;
            while (at.Parent is MemberAccessExpressionSyntax read && read.Expression == at)
                at = read;
            return at != use && !(at.Parent is InvocationExpressionSyntax) && model.GetTypeInfo(at).Type is ITypeSymbol type && (type.IsValueType || type.SpecialType == SpecialType.System_String)
                && !(at.Parent is AssignmentExpressionSyntax set && set.Left == at) && !(at.Parent is PostfixUnaryExpressionSyntax) && !(at.Parent is PrefixUnaryExpressionSyntax u && (u.IsKind(SyntaxKind.PreIncrementExpression) || u.IsKind(SyntaxKind.PreDecrementExpression)))
                && !(at.Parent is ArgumentSyntax handed && !handed.RefKindKeyword.IsKind(SyntaxKind.None));
        }

        // The statements a refusal of the whole statement is said of
        readonly HashSet<SyntaxNode> dataSaid = new HashSet<SyntaxNode>();

        // What a call stores of what it is handed: a list's Add and Insert, a map's Add.
        void DataStoredBy(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!Stores(call, method))
                return;
            foreach (var argument in call.ArgumentList.Arguments)
                DataStored(argument.Expression, "`" + ((MemberAccessExpressionSyntax)call.Expression).Expression + "`");
        }

        static bool Stores(InvocationExpressionSyntax call, IMethodSymbol method) =>
            call.Expression is MemberAccessExpressionSyntax && method.ContainingType?.ContainingNamespace?.ToDisplayString() == "System.Collections.Generic"
            && method.Name is "Add" or "Insert" or "AddRange" or "InsertRange" or "Enqueue" or "Push" or "TryAdd" or "AddFirst" or "AddLast";

        // What a method gives back of a changed class is one it made: a place's own would reach the caller as a copy.
        void DataReturned(ExpressionSyntax value)
        {
            var type = model.GetTypeInfo(value).Type;
            if (type == null || !HoldsChanged(type) || IsNull(value) || IsFreshData(value) || GivesNew(value))
                return;
            string name = DataIn(type).First(IsChanged).Name;
            RefuseAt(value, "PCS0536", IsDataClass(type)
                ? $"This returns a copy of the `{name}` in `{Brief(value)}`, so the caller's changes would be lost. Return its index (an `int`, -1 for none)."
                : $"This returns copies of the `{name}` objects in `{Brief(value)}`, so the caller's changes would be lost. Return their indexes (`List<int>`).");
        }
    }
}
