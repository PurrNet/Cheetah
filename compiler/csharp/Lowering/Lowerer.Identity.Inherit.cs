// Classes under classes: an identity that derives from another (`class Harvester : Unit`). Each class is a component of
// the fields it declares, and an entity of a class has the components of every class above it too. What the simulation
// runs for an entity is the most derived body, picked by archetype where the code runs for many entities (a system, a
// handler, a view: one for each set of classes on which every call resolves the same way, so no entity is tested) and by
// a test of the entity's components where it runs for one named through a reference.
//
// Words used here. A class's *lineage* is it and the identities above it. A *slot* is the method a chain of overrides
// starts from. A *region* is the set of most derived classes one copy of a body runs for, named by its *root*: the
// root's subtree, less the subtrees of the regions below it. A *view* is the class a body is compiled for: calls on the
// entity's own identity resolve as they do for that class.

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
        // ---- The tree ----

        Dictionary<INamedTypeSymbol, List<INamedTypeSymbol>> subclasses;

        // The identities that derive from each, directly, in the files' order.
        Dictionary<INamedTypeSymbol, List<INamedTypeSymbol>> Subclasses
        {
            get
            {
                if (subclasses != null)
                    return subclasses;
                subclasses = new Dictionary<INamedTypeSymbol, List<INamedTypeSymbol>>(SymbolEqualityComparer.Default);
                var seen = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
                foreach (var tree in GameTrees())
                {
                    var m = ModelOf(tree);
                    foreach (var declared in tree.Declared<ClassDeclarationSyntax>())
                    {
                        if (!(m.GetDeclaredSymbol(declared) is INamedTypeSymbol type) || !seen.Add(type) || !(BaseIdentity(type) is INamedTypeSymbol above))
                            continue;
                        if (Lineage(type).Skip(1).Any(a => a.IsGenericType || !Same(a.ContainingAssembly, compilation.Assembly)))
                            continue;
                        if (!subclasses.TryGetValue(above, out var list))
                            subclasses[above] = list = new List<INamedTypeSymbol>();
                        list.Add(type);
                    }
                }
                return subclasses;
            }
        }

        // Whether any identity of the game derives from another: nothing here does anything where none does.
        bool Inherits => Subclasses.Count > 0;

        static INamedTypeSymbol BaseIdentity(INamedTypeSymbol type) => type?.BaseType is INamedTypeSymbol above && IsIdentity(above) ? above : null;

        // The class and the identities above it, nearest first.
        static IEnumerable<INamedTypeSymbol> Lineage(INamedTypeSymbol type)
        {
            for (; type != null && IsIdentity(type); type = type.BaseType)
                yield return type;
        }

        static bool IsUnder(INamedTypeSymbol type, INamedTypeSymbol over) => over != null && Lineage(type).Any(l => Same(l, over));

        // `owner` is an identity above `type`: a member of it is the same entity's component of that class.
        static bool IsAbove(INamedTypeSymbol owner, INamedTypeSymbol type) => owner != null && type != null && !Same(owner, type) && IsIdentity(owner) && IsUnder(type, owner);

        List<INamedTypeSymbol> Subtree(INamedTypeSymbol type)
        {
            var list = new List<INamedTypeSymbol> { type };
            for (int i = 0; i < list.Count; i++)
                if (Subclasses.TryGetValue(list[i], out var below))
                    list.AddRange(below);
            return list;
        }

        bool HasSubclasses(INamedTypeSymbol type) => type != null && Subclasses.ContainsKey(type);

        // ---- Overrides ----

        static bool Overridable(IMethodSymbol method) => method != null && !method.IsStatic && (method.IsVirtual || method.IsAbstract || method.IsOverride);

        // The method a chain of overrides starts from.
        static IMethodSymbol Slot(IMethodSymbol method)
        {
            method = method.OriginalDefinition;
            while (method.OverriddenMethod != null)
                method = method.OverriddenMethod.OriginalDefinition;
            return method;
        }

        // The method of `type` itself that fills the slot, or null.
        static IMethodSymbol Declared(INamedTypeSymbol type, IMethodSymbol slot) =>
            type.GetMembers(slot.Name).OfType<IMethodSymbol>().FirstOrDefault(m => Same(Slot(m), slot) && (m.IsOverride || Same(m.OriginalDefinition, slot)))?.OriginalDefinition;

        // The body a call of `method` runs for an entity whose most derived class is `type` (or under it, where nothing
        // between overrides it).
        static IMethodSymbol Resolve(INamedTypeSymbol type, IMethodSymbol method)
        {
            method = method.OriginalDefinition;
            if (!Overridable(method) || type == null)
                return method;
            var slot = Slot(method);
            foreach (var at in Lineage(type))
                if (Declared(at, slot) is IMethodSymbol found)
                    return found;
            return method;
        }

        // The classes strictly under `over` that override the slot.
        List<INamedTypeSymbol> Overriders(IMethodSymbol method, INamedTypeSymbol over)
        {
            var slot = Slot(method);
            return Subtree(over).Skip(1).Where(c => Declared(c, slot) != null).ToList();
        }

        // Every body that may run in an identity's method's place: each override of it
        IEnumerable<IMethodSymbol> OverridesOf(IMethodSymbol method) => Inherits && Overridable(method) && IsIdentity(method.ContainingType)
            ? Overriders(method, method.ContainingType).Select(c => Declared(c, Slot(method))) : Enumerable.Empty<IMethodSymbol>();

        // The classes under a method's that override it, nearest alone (a class under one of them is it too): none
        // where nothing derives from the method's class, or it can't be overridden.
        IEnumerable<INamedTypeSymbol> OwnBelow(IMethodSymbol method)
        {
            if (!Inherits || !Overridable(method) || !HasSubclasses(method.ContainingType))
                return Enumerable.Empty<INamedTypeSymbol>();
            var below = Overriders(method, method.ContainingType);
            return below.Where(b => !below.Any(a => !Same(a, b) && IsUnder(b, a)));
        }

        // A call on the entity's own identity whose body turns on which class under `over` the entity is.
        bool IsOpen(IMethodSymbol method, INamedTypeSymbol over) =>
            Inherits && Overridable(method) && over != null && IsIdentity(method.ContainingType) && Overriders(method, over).Count > 0;

        // ---- What the facts are told ----

        // The open calls on the code's own entity, each with the bodies it may run.
        readonly Dictionary<CallSite, List<IMethodSymbol>> openSites = new Dictionary<CallSite, List<IMethodSymbol>>();

        static bool IsThisOrBase(ExpressionSyntax e) => e != null && (Strip(e) is ThisExpressionSyntax || Strip(e) is BaseExpressionSyntax);

        static bool IsBaseCall(InvocationExpressionSyntax call) =>
            call.Expression is MemberAccessExpressionSyntax access && Strip(access.Expression) is BaseExpressionSyntax;

        // The component of the code's own entity a member of `owner` is on: the code's own class's, or that of a class
        // above it, which the entity has too.
        Bound OwnerBound(Facts f, INamedTypeSymbol owner, SyntaxNode at)
        {
            if (f.Self == null || !IsAbove(owner, f.Self.Type))
                return f.Self;
            return f.Bind(owner, true, at, f.Method);
        }

        // A call of an identity's method that Facts.Call has made a site of: one on the code's own entity resolves for
        // its class where nothing under it overrides (Roslyn names the slot's method, which may not be what runs), and is
        // open where something does: its bodies are found per view (below). One through a reference that may run more
        // than one body is open too: it goes through a function that tests the entity (Dispatch).
        void InheritedSite(Facts f, CallSite site, ExpressionSyntax receiver)
        {
            if (!Inherits || site.Callee.IsStatic || !IsIdentity(site.Callee.ContainingType))
                return;
            if (receiver != null && Strip(receiver) is BaseExpressionSyntax)
            {
                site.Base = true; // `base.M()` runs the body it names
                return;
            }
            if (site.Through == null && site.Looked == null)
            {
                // On the code's own entity, a call of a method of a class above the code's is of the code's class
                var over = site.Receiver == null ? null : site.Receiver.Type;
                if (over != null && IsAbove(over, f.Identity))
                    over = f.Identity;
                if (over == null || !IsOpen(site.Callee, over))
                {
                    site.Callee = Resolve(over, site.Callee);
                    return;
                }
                openSites[site] = Subtree(over).Select(c => Resolve(c, site.Callee)).Where(m => !m.IsAbstract).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default).ToList();
                return;
            }
            if (site.Through != null && f.Model.GetTypeInfo(Strip(site.Through)).Type is INamedTypeSymbol named && IsIdentity(named))
            {
                if (IsOpen(site.Callee, named))
                    openSites[site] = Subtree(named).Select(c => Resolve(c, site.Callee)).Where(m => !m.IsAbstract).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default).ToList();
                else
                    site.Callee = Resolve(named, site.Callee);
            }
        }

        bool IsOpenSite(CallSite site) => openSites.Count > 0 && openSites.ContainsKey(site);

        // Every body an open call may run is learned, and is the simulation's where the call is.
        void LearnTargets(Facts f)
        {
            if (openSites.Count == 0)
                return;
            foreach (var site in f.Calls)
                if (openSites.TryGetValue(site, out var targets))
                    foreach (var target in targets)
                        Learn(target);
        }

        void MarkTargets(Facts f, bool match, bool local)
        {
            if (openSites.Count == 0)
                return;
            foreach (var site in f.Calls)
                if (openSites.TryGetValue(site, out var targets))
                    foreach (var target in targets)
                        if (facts.TryGetValue(target, out var callee))
                            Mark(callee, match, local);
        }

        // The bodies that code runs without being handed what they reach: those an open call on its own entity picks between, one a
        // command picks, a property of a component it looked up (Reach). An entity with one is given the Transform it reaches
        readonly HashSet<IMethodSymbol> pickedByClass = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        // What an open call through a reference reaches of that entity: what each body it may run reads and changes of
        // its components, through the World. (An open call on the code's own entity is settled per view.)
        bool ReachTargets(Facts f, CallSite site)
        {
            if (!openSites.TryGetValue(site, out var targets))
                return false;
            bool changed = false;
            foreach (var target in targets)
                if (facts.TryGetValue(target, out var body))
                    changed |= PassesForMember(f, body);
            if (site.Through == null)
            {
                // Open call on this entity (`ApplyEffect(player)`): what its bodies reach is purrc's to hand on; what they
                // change of what they're passed, and which entities they need of it, is settled here
                foreach (var target in targets)
                {
                    if (!facts.TryGetValue(target, out var callee))
                        continue;
                    changed |= pickedByClass.Add(target);
                    foreach (var argument in site.Arguments)
                    {
                        if (argument.Parameter.Ordinal >= target.Parameters.Length)
                            continue;
                        var theirs = target.Parameters[argument.Parameter.Ordinal];
                        if (!callee.Aliases.TryGetValue(theirs, out var parameter) || IsReferenceParameter(theirs))
                            continue;
                        var use = Max(parameter.Use, Access.Read);
                        if (argument.Bound == null && use == Access.Write && Strip(argument.Value) is IdentifierNameSyntax named
                            && f.Model.GetSymbolInfo(named).Symbol is ILocalSymbol local && f.Lookups.TryGetValue(local, out var looked) && !looked.Written)
                        {
                            looked.Written = true;
                            changed = true;
                        }
                        if (argument.Bound != null)
                            changed |= Raise(ref argument.Bound.Use, use);
                        else if (HeldOf(argument.Value, f) is Held passed)
                            changed |= Reached(f, HandedAs(passed, theirs.Type, argument.Value, f), use);
                        if (HandedComponent(callee, parameter) && parameter.EntityHanded)
                            changed |= EntityPassed(f, argument);
                    }
                }
                return changed;
            }
            var through = HeldOf(site.Through, f);
            foreach (var target in targets)
            {
                if (!facts.TryGetValue(target, out var callee))
                    continue;
                if (callee.WorldParameter == null)
                    changed |= Raise(ref f.World, callee.World);
                if (GodotWrites(callee))
                    changed |= Raise(ref f.World, Access.Write);
                // ...and through an interface, the components of the class the body is of (Identity.Interfaces)
                if ((through ?? InterfaceHeld(site, target, f)) is Held by)
                    changed |= ReachLineage(f, by, callee);
                // What it is handed, its caller holds, as Reach does for a call that runs one body
                foreach (var argument in site.Arguments)
                {
                    if (argument.Parameter.Ordinal >= target.Parameters.Length || IsReferenceParameter(argument.Parameter))
                        continue;
                    // (the entity, where a body it may run takes that: Dispatcher.Whole)
                    if (HandedWhole(argument.Parameter, new[] { target }))
                        changed |= EntityPassed(f, argument);
                    if (!callee.Aliases.TryGetValue(target.Parameters[argument.Parameter.Ordinal], out var parameter))
                        continue;
                    var use = Max(parameter.Use, Access.Read);
                    if (argument.Bound != null)
                        changed |= Raise(ref argument.Bound.Use, use);
                    else if (HeldOf(argument.Value, f) is Held passed)
                        changed |= Reached(f, HandedAs(passed, argument.Parameter.Type, argument.Value, f), use);
                }
            }
            // Which body runs is asked of the World
            changed |= Raise(ref f.World, Access.Read);
            return changed;
        }

        // A method called for another entity is handed that entity's components of its class and of the classes above
        // it, each read or changed through the World.
        bool ReachLineage(Facts f, Held through, Facts callee)
        {
            bool changed = false;
            if (through.Kind == Hold.Own)
                return false;
            // (a body of a class under the row's reads that class's component, asked of the World: the row's own isn't read)
            if (callee.Self != null && callee.Self.Use != Access.None
                && !(callee.Self.Use != Access.Write && through.Kind == Hold.Found && through.Type != null && IsAbove(through.Type, callee.Self.Type)))
                changed |= Reached(f, Rebase(through, callee.Self.Type, f) ?? through, callee.Self.Use);
            if (callee.Self != null && Inherits)
                foreach (var above in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None && IsAbove(b.Type, callee.Self.Type)))
                    changed |= Reached(f, Rebase(through, above.Type, f) ?? through, above.Use);
            // ...and its Transform and its other components (Identity.Entities, Beyond)
            changed |= ReachBeyond(f, through, callee);
            return changed;
        }

        // A field of a class above the one the code holds: the same entity's component of that class. The held as it
        // is where there's nothing to change; null where a row of a query holds it, which has the class's alone.
        Held Rebase(Held held, INamedTypeSymbol owner, Facts f)
        {
            if (held == null || held.Transform || owner == null || held.Type == null || !IsAbove(owner, held.Type))
                return held;
            switch (held.Kind)
            {
                case Hold.Own:
                case Hold.Lookup:
                    return new Held { Kind = Hold.Own, Type = owner, Bound = f?.Find(owner) ?? held.Bound };
                case Hold.Reference:
                    return new Held { Kind = Hold.Reference, Type = owner, Variable = held.Variable, Entity = held.Entity, Previous = held.Previous };
            }
            return null;
        }

        // What a method is handed for a parameter of a class above the one held: the same entity's component of that class,
        // which a query's row doesn't have, so it's read and changed through the World.
        Held HandedAs(Held held, ITypeSymbol asked, ExpressionSyntax e, Facts f) =>
            !(asked is INamedTypeSymbol owner) ? held
            : Rebase(held, owner, f) ?? BesideRow(held, owner, e, held.Variable) ?? held;

        // A query's row holds the component of its class alone: that of a class above it is read and changed through the
        // World, by the row's entity. Null for what is no row. `loop`: the row's own variable, where the loop is known to change it.
        static Held BesideRow(Held held, INamedTypeSymbol owner, ExpressionSyntax row, ISymbol loop = null) => held != null && row != null && (held.Kind == Hold.Found || held.Kind == Hold.Row)
            ? new Held { Kind = Hold.Reference, Type = owner, Variable = loop, Entity = row, Previous = held.Previous } : null;

        // A field of a class above the one the code holds, where that is neither the code's own entity's nor a row's:
        // refused, with what to write.
        Held NotOnRow(ExpressionSyntax at, Held held, INamedTypeSymbol owner)
        {
            var on = ReceiverOf(at);
            if (BesideRow(held, owner, on) is Held beside)
                return beside;
            var name = at is MemberBindingExpressionSyntax asked ? asked.Name : (at as MemberAccessExpressionSyntax)?.Name;
            RefuseAt(at, "PCS0525", $"`{on}` only has the fields of `{held.Type.Name}`, and `{name}` is a field of `{owner.Name}`. Loop over `FindAll<{owner.Name}>()`, or read `{on}.GetComponent<{owner.Name}>().{name}`.");
            return held;
        }

        // The component a member of `owner` names where the code's own class is under it: the binding of that class.
        string OwnerName(INamedTypeSymbol owner) =>
            code?.Self != null && !Same(owner, code.Self.Type) && code.Find(owner) is Bound bound && bound.Name != null ? bound.Name : code?.Self?.Name;

        // A component the code holds of its own entity, or that entity's of the class above it a member is of.
        Bound OnOwner(Facts f, Bound bound, INamedTypeSymbol owner, SyntaxNode at)
        {
            if (bound == null || !Inherits || !IsAbove(owner, bound.Type))
                return bound;
            bound.OfAbove |= HandedComponent(f, bound); // (its entity may be another than the code's own)
            return f.Bind(owner, true, at, f.Method);
        }

        // `body.hp = 5;` where `body` is a component of the code's own entity and `hp` a field of a class above it.
        bool OwnerWritten(Facts f, MemberAccessExpressionSyntax access, ISymbol symbol)
        {
            if (!Inherits || !(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic || !(BoundOf(access.Expression, f) is Bound bound)
                || !IsAbove(symbol.ContainingType, bound.Type))
                return false;
            OnOwner(f, bound, symbol.ContainingType, access).Use = Access.Write;
            return true;
        }

        // The components an entity of this class needs for what it is, before anything its code says: those of the
        // classes above it, and what each of those needs.
        IEnumerable<Need> LineageNeeds(INamedTypeSymbol identity, IReadOnlyList<INamedTypeSymbol> with)
        {
            if (!Inherits || BaseIdentity(identity) == null)
                yield break;
            var at = identity.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().FirstOrDefault();
            var said = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default) { identity };
            foreach (var above in Lineage(identity).Skip(1))
                if (said.Add(above))
                    yield return new Need { Type = above, At = (SyntaxNode)at?.BaseList ?? at };
            foreach (var need in NeedsOf(BaseIdentity(identity), out _, with))
                if (said.Add(need.Type))
                    yield return need;
        }

        // Whether the code of a class above reaches the entity's Transform, which an entity of this class runs.
        bool LineageTransform(INamedTypeSymbol identity) => Inherits && BaseIdentity(identity) is INamedTypeSymbol above && NeedsTransform(above);

        // A component made in a Spawn that gives the entity `needed` too: a class under it.
        static bool Gives(ITypeSymbol made, INamedTypeSymbol needed) => made is INamedTypeSymbol type && IsIdentity(type) && IsAbove(needed, type);

        // ---- Marks ----

        // An override is the same kind of method as the one it replaces, marked or not: what Purr runs it as is said
        // where the slot is declared.
        static AttributeData InheritedMark(ISymbol symbol, string name)
        {
            if (!(symbol is IMethodSymbol method) || !method.IsOverride || method.OverriddenMethod == null || Array.IndexOf(Entries, name) < 0 && name != "Local")
                return null;
            // Its own mark, where it has one, says what it is
            foreach (var kind in Entries)
                if (method.GetAttributes().Any(a => a.AttributeClass?.Name == kind + "Attribute" && IsApiSpace(a.AttributeClass.ContainingNamespace)))
                    return null;
            return Attribute(method.OverriddenMethod, name);
        }

        // An override, or the slot it fills, that Purr runs: an override marked as another kind than the method it
        // replaces is refused, and an abstract one has no body of its own to lower.
        bool OverrideKept(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind)
        {
            if (method.IsAbstract)
                return false;
            if (!method.IsOverride || method.OverriddenMethod == null)
                return true;
            var replaced = method.OverriddenMethod;
            var was = Entries.Where(k => Has(replaced, k)).ToList();
            if (was.Count == 1 && was[0] == kind)
            {
                if (kind == "On" && OnEventType(method) is INamedTypeSymbol own && OnEventType(replaced) is INamedTypeSymbol parent && !Same(own, parent))
                {
                    Report(syntax.Identifier, "PCS0501", $"`{method.Name}` is `[On<{EventDisplay(own)}>]`, but the method it overrides, `{replaced.ContainingType.Name}.{replaced.Name}`, is `[On<{EventDisplay(parent)}>]`. Use the same event on both.");
                    return false;
                }
                return true;
            }
            Report(syntax.Identifier, "PCS0501", was.Count == 0
                ? $"`{method.Name}` is [{kind}], but the method it overrides, `{replaced.ContainingType.Name}.{replaced.Name}`, has no attribute. Mark that one [{kind}] too, or rename this one."
                : $"`{method.Name}` is [{kind}], but the method it overrides, `{replaced.ContainingType.Name}.{replaced.Name}`, is [{was[0]}]. Mark this one [{was[0]}], or rename it.");
            return false;
        }

        // ---- Names ----

        // What is being lowered in a view that isn't its class's own: the method and the name it has there.
        IMethodSymbol viewed;
        string viewedName;

        // A method's Purr name where it is being lowered: its own, or the one it has in the view it's lowered in.
        string ViewName(IMethodSymbol method) => viewed != null && Same(viewed, method.OriginalDefinition) ? viewedName : PurrName(method);

        string DeclaredName(ISymbol symbol) => symbol is IMethodSymbol method ? ViewName(method) : PurrName(symbol);

        // ---- The class ----

        // Whether `symbol` is an identity this step lowers, saying why where it isn't. One under another is (the
        // components are one per class), and so is an abstract class (a component no entity has alone); a generic class
        // isn't, nor one under it.
        bool IdentityKept(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            if (symbol.IsGenericType)
            {
                Report(syntax.Identifier, "PCS0500", $"`{symbol.Name}` is generic, which a simulated class can't be. Write a class for each type, and put what they share in a base class: `class {symbol.Name}Base : SimulatedIdentity {{ ... }}`.");
                return false;
            }
            var above = BaseIdentity(symbol);
            if (above == null)
                return true;
            if (above.IsGenericType)
            {
                var at = syntax.BaseList?.Types.FirstOrDefault()?.GetLocation() ?? syntax.Identifier.GetLocation();
                // A `Singleton<T>`'s `static T Instance`: what to declare in this class instead, typed as it is made here
                var kept = above.GetMembers().Where(IsStaticCandidateOfGeneric).Select(s => $"`public static {Describe(StaticType(s))} {s.Name}`").ToList();
                string statics = kept.Count == 0 ? "" : $" Declare {string.Join(", ", kept)} in `{symbol.Name}` too.";
                Report(at, "PCS0500", $"`{symbol.Name}` derives from `{Describe(above)}`, and a simulated class can't be generic. Derive from `SimulatedIdentity`, or from a class without type parameters that has `{above.Name}`'s fields." + statics);
                return false;
            }
            if (!Same(above.ContainingAssembly, compilation.Assembly))
            {
                var at = syntax.BaseList?.Types.FirstOrDefault()?.GetLocation() ?? syntax.Identifier.GetLocation();
                string other = above.ContainingAssembly?.Name ?? "another assembly";
                Report(at, "PCS0501", $"`{symbol.Name}` derives from `{above.Name}`, which is in another assembly (`{other}`). Keep both classes in the same assembly.");
                return false;
            }
            if (identitiesRefused.Contains(above))
                return false; // Said of the class above
            for (var a = BaseIdentity(above); a != null; a = BaseIdentity(a))
                if (a.IsGenericType || !Same(a.ContainingAssembly, compilation.Assembly))
                    return false; // Said of the class above
            return true;
        }

        // A member that hides one of a class above (with `new` or without it): two members of one name, which one a
        // line reaches turning on the type it's written through. Refused, with what to write.
        void Hides(ClassDeclarationSyntax syntax, INamedTypeSymbol symbol)
        {
            if (BaseIdentity(symbol) == null)
                return;
            var m = ModelOf(syntax.SyntaxTree);
            foreach (var member in syntax.Members)
            {
                if (!(member is MemberDeclarationSyntax declared))
                    continue;
                bool isNew = declared.Modifiers.Any(mod => mod.IsKind(SyntaxKind.NewKeyword));
                foreach (var (token, sym, what) in DeclaredMembers(member, m))
                {
                    if (token == default)
                        continue;
                    var hidden = HiddenInLineage(symbol, sym);
                    if (isNew)
                    {
                        string owner = hidden?.ContainingType?.Name ?? symbol.BaseType.Name;
                        Report(token, "PCS0501", $"`{token.ValueText}` is `new`, which hides the {what} in `{owner}`. "
                            + (what == "field" || what == "event" || (sym?.IsStatic ?? false)
                                ? "Rename one of them."
                                : $"To replace it, make `{owner}`'s `virtual` and write `override` here. Otherwise rename this one."));
                        continue;
                    }
                    if (hidden == null)
                        continue;
                    string hiddenOwner = hidden.ContainingType.Name;
                    bool canOverride = !sym.IsStatic && !hidden.IsStatic
                        && (sym is IMethodSymbol && hidden is IMethodSymbol || sym is IPropertySymbol && hidden is IPropertySymbol);
                    if (canOverride && (hidden.IsVirtual || hidden.IsAbstract || hidden.IsOverride))
                        Report(token, "PCS0501", $"`{token.ValueText}` hides `{hiddenOwner}.{token.ValueText}`. Override it (`{OverrideOf(hidden)}`), or rename this one.");
                    else if (canOverride && hidden.DeclaredAccessibility == Accessibility.Private)
                        Report(token, "PCS0501", $"`{token.ValueText}` and `{hiddenOwner}.{token.ValueText}` would both run in the simulation, where Unity runs only `{symbol.Name}`'s. Make `{hiddenOwner}.{token.ValueText}` `protected virtual` and write `override` here, or rename one.");
                    else if (canOverride)
                        Report(token, "PCS0501", $"`{token.ValueText}` hides `{hiddenOwner}.{token.ValueText}`. Mark `{hiddenOwner}.{token.ValueText}` `virtual` and write `override` here, or rename one.");
                    else
                        Report(token, "PCS0501", $"`{token.ValueText}` hides `{hiddenOwner}.{token.ValueText}`. Rename one of them.");
                }
            }
        }

        static IEnumerable<(SyntaxToken Token, ISymbol Symbol, string Kind)> DeclaredMembers(MemberDeclarationSyntax member, SemanticModel m)
        {
            switch (member)
            {
                case MethodDeclarationSyntax method:
                    yield return (method.Identifier, m.GetDeclaredSymbol(method), "method");
                    break;
                case PropertyDeclarationSyntax property:
                    yield return (property.Identifier, m.GetDeclaredSymbol(property), "property");
                    break;
                case FieldDeclarationSyntax field:
                    foreach (var v in field.Declaration.Variables)
                        yield return (v.Identifier, m.GetDeclaredSymbol(v), "field");
                    break;
                case EventDeclarationSyntax ev:
                    yield return (ev.Identifier, m.GetDeclaredSymbol(ev), "event");
                    break;
                case EventFieldDeclarationSyntax evField:
                    foreach (var v in evField.Declaration.Variables)
                        yield return (v.Identifier, m.GetDeclaredSymbol(v), "event");
                    break;
            }
        }

        static ISymbol HiddenInLineage(INamedTypeSymbol symbol, ISymbol declared)
        {
            if (declared == null || declared.IsOverride || declared.IsImplicitlyDeclared)
                return null;
            if (declared is IMethodSymbol dm0 && dm0.MethodKind != MethodKind.Ordinary)
                return null;
            foreach (var above in Lineage(symbol).Skip(1))
            {
                foreach (var candidate in above.GetMembers(declared.Name))
                {
                    if (candidate.IsImplicitlyDeclared)
                        continue;
                    if (candidate is IMethodSymbol cm && cm.MethodKind != MethodKind.Ordinary)
                        continue;
                    if (candidate.DeclaredAccessibility == Accessibility.Private)
                    {
                        if (declared is IMethodSymbol dm1 && candidate is IMethodSymbol hm1
                            && !dm1.IsStatic && !hm1.IsStatic && UnityMessages.Contains(dm1.Name))
                            return hm1;
                        continue;
                    }
                    if (declared is IMethodSymbol dm)
                    {
                        if (candidate is IMethodSymbol hm)
                        {
                            if (SameSignature(dm, hm))
                                return hm;
                        }
                        else if (candidate is IFieldSymbol || candidate is IPropertySymbol || candidate is IEventSymbol)
                            return candidate;
                    }
                    else if (candidate is IFieldSymbol || candidate is IPropertySymbol || candidate is IEventSymbol || candidate is IMethodSymbol)
                        return candidate;
                }
            }
            return null;
        }

        static bool SameSignature(IMethodSymbol a, IMethodSymbol b)
        {
            if (a.TypeParameters.Length != b.TypeParameters.Length || a.Parameters.Length != b.Parameters.Length)
                return false;
            for (int i = 0; i < a.Parameters.Length; i++)
            {
                var ap = a.Parameters[i];
                var bp = b.Parameters[i];
                if ((ap.RefKind == RefKind.None) != (bp.RefKind == RefKind.None))
                    return false;
                if (ap.Type is ITypeParameterSymbol at && bp.Type is ITypeParameterSymbol bt
                    && at.DeclaringMethod != null && bt.DeclaringMethod != null)
                {
                    if (at.Ordinal != bt.Ordinal)
                        return false;
                    continue;
                }
                if (!Same(ap.Type, bp.Type))
                    return false;
            }
            return true;
        }

        // The JSON of a class's base for Unity's side: `"base": "Unit"` (the bake writes that component's values too).
        string BaseKey(INamedTypeSymbol symbol) =>
            BaseIdentity(symbol) is INamedTypeSymbol above ? ", \"base\": " + Json(Qualified(above)) : "";

        // ---- Where entities are made ----

        // `new Harvester { load = 2, hp = 50 }` in a Spawn: the components of the class and of each above it, each with
        // the fields its class declares. Null where the class is under none.
        string LineageCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type, List<KeyValuePair<string, string>> later)
        {
            if (!Inherits || BaseIdentity(type) == null)
                return null;
            var parts = Lineage(type).Select(t => (Type: t, Fields: new List<string>())).ToList();
            List<string> part(string name)
            {
                foreach (var p in parts)
                    if (p.Type.GetMembers(name).Any(m => m is IFieldSymbol || m is IPropertySymbol))
                        return p.Fields;
                return parts[0].Fields;
            }
            foreach (var init in creation.Initializer?.Expressions ?? default)
            {
                if (!(init is AssignmentExpressionSyntax a && a.Left is IdentifierNameSyntax field))
                {
                    Report(init, "PCS0142", "Set fields by name here: `field = value`.");
                    continue;
                }
                if (later != null && later.Any(set => set.Key == field.Identifier.ValueText))
                    continue;
                var owner = (model.GetSymbolInfo(field).Symbol as ISymbol)?.ContainingType;
                (owner != null ? parts.FirstOrDefault(p => Same(p.Type, owner)).Fields ?? parts[0].Fields : part(field.Identifier.ValueText))
                    .Add(Word(field.Identifier.ValueText) + " = " + Expression(a.Right));
            }
            if (later != null)
                foreach (var set in later)
                    part(set.Key).Add(Word(set.Key) + " = " + set.Value);
            return string.Join(", ", parts.Select(p => p.Fields.Count == 0 ? ComponentName(p.Type) : ComponentName(p.Type) + " { " + string.Join(", ", p.Fields) + " }"));
        }

        // A Spawn of two classes of one tree, neither above the other: an entity has one class of a tree.
        void SiblingsSpawned(InvocationExpressionSyntax call, List<ITypeSymbol> types)
        {
            if (!Inherits)
                return;
            var made = types.OfType<INamedTypeSymbol>().Where(IsIdentity).ToList();
            for (int i = 0; i < made.Count; i++)
                for (int j = i + 1; j < made.Count; j++)
                    if (Same(Lineage(made[i]).Last(), Lineage(made[j]).Last()))
                    {
                        Report(call, "PCS0505", Same(made[i], made[j]) || IsUnder(made[i], made[j]) || IsUnder(made[j], made[i])
                            ? $"`new {(IsUnder(made[i], made[j]) ? made[j].Name : made[i].Name)}(...)` isn't needed, because {An(IsUnder(made[i], made[j]) ? made[i].Name : made[j].Name)} is already one. Remove it, and set its fields in `new {(IsUnder(made[i], made[j]) ? made[i].Name : made[j].Name)}(...)`."
                            : $"An entity can't be both {An(made[i].Name)} and {An(made[j].Name)}, which both derive from `{Lineage(made[i]).Intersect(Lineage(made[j]), SymbolEqualityComparer.Default).First().Name}`. Spawn two entities, or one class with what both need.");
                        return;
                    }
        }

        // ---- Commands ----

        // A [Command] is one, sent to an entity by its name, whatever class the entity is: it isn't split by class as
        // what runs every tick is. One that is overridden is refused with what to write: a virtual method it calls, which
        // runs as each class's (PicksItsOwn).
        bool CommandKept(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!Inherits || method.IsStatic || !IsIdentity(method.ContainingType))
                return true;
            var own = method.ContainingType;
            string call = $"Make it call a method that can, and override that: `protected virtual void Do{method.Name}()` in `{Slot(method).ContainingType.Name}`.";
            if (method.IsOverride || Overridable(method) && Overriders(method, own).Count > 0)
            {
                Report(syntax.Identifier, "PCS0501", $"`{method.Name}` is a [Command], which can't be {(method.IsOverride ? "an override" : "overridden")}. {call}");
                return false;
            }
            return true;
        }

        // A command is one, whichever class its entity is (a system has a copy for each region: EntryRegions). What it calls
        // of its own entity that a class under its own overrides, itself or through what it calls, is picked as it is for
        // another entity's, and so is a property it reads.
        bool PicksItsOwn => viewed == null && code != null && OneForAll(code);

        // ...and as the facts have it: what that body reads of the entity, the function that picks it asks the World for
        bool PicksItsOwnAt(Facts f, CallSite site) =>
            OneForAll(f) && f.Identity != null && !site.Base && site.Through == null && site.Looked == null && site.Receiver != null && !site.Callee.IsStatic
            && (Same(site.Receiver.Type, f.Identity) || IsAbove(site.Receiver.Type, f.Identity)) && TurnsOnClass(site.Callee, f.Identity);

        bool OneForAll(Facts f) => Inherits && f.Entry && Has(f.Method, "Command");

        // ---- Added and removed ----

        // "a `Unit`", "an `Aura`", "an `Upgrade`": a U that sounds as "you" (a consonant, then a vowel) takes "a"
        static string An(string name)
        {
            char first = char.ToUpperInvariant(name[0]);
            bool you = first == 'U' && name.Length > 2 && "aeiou".IndexOf(char.ToLowerInvariant(name[1])) < 0 && "aeiouy".IndexOf(char.ToLowerInvariant(name[2])) >= 0;
            return ("AEIOU".IndexOf(first) >= 0 && !you ? "an `" : "a `") + name + "`";
        }

        // `protected override int Fire(int times)`, `protected override int Range`: how a class under writes its own.
        static string OverrideOf(ISymbol member)
        {
            string access = member.DeclaredAccessibility == Accessibility.Public ? "public" : member.DeclaredAccessibility == Accessibility.Internal ? "internal" : "protected";
            if (member is IPropertySymbol p)
                return $"{access} override {p.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {p.Name}";
            var m = (IMethodSymbol)member;
            return $"{access} override {m.ReturnType.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat)} {m.Name}({string.Join(", ", m.Parameters.Select(x => x.Type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat) + " " + x.Name))})";
        }

        // `AddComponent<Harvester>()`: the components of the classes above it come with it.
        string AddedAbove(ITypeSymbol type) =>
            Inherits && type is INamedTypeSymbol named ? string.Concat(Lineage(named).Skip(1).Select(a => ", " + ComponentName(a))) : "";

        // `Destroy(harvester)` / `RemoveComponent<Unit>()`: C# destroys the script, the fields of the classes above it
        // with it, and any class under it, which GetComponent of this class would have found.
        string RemovedWith(ITypeSymbol type) =>
            Inherits && type is INamedTypeSymbol named && IsIdentity(named)
                ? string.Concat(Lineage(named).Skip(1).Concat(Subtree(named).Skip(1)).Select(a => ", " + ComponentName(a)))
                : "";

        // `RemoveComponent<Harvester>()` where `Harvester : Unit`: an entity is one class of its tree, so `Harvester`
        // can't be taken off while keeping `Unit` (and removing `Unit` unconditionally would strip `Unit` off any
        // entity of the tree that isn't a `Harvester`). Refused, with what to write.
        string TreeRemoved(InvocationExpressionSyntax call, ITypeSymbol type)
        {
            if (!Inherits || !(type is INamedTypeSymbol removed) || !IsIdentity(removed) || BaseIdentity(removed) == null)
                return null;
            var root = Lineage(removed).Last();
            return RefuseAt(call, "PCS0505", $"`{removed.Name}` can't be removed alone, because it derives from `{root.Name}`. Use `RemoveComponent<{root.Name}>()` to remove the whole script, or make `{removed.Name}` a separate `SimulatedIdentity`.");
        }

        // A class added to an entity known to be of its tree already: in C# the object would be a second one, with
        // fields of its own for the classes both derive from, and an entity has one component of a class. Refused,
        // with what to write.
        string TreeAdded(InvocationExpressionSyntax call, ExpressionSyntax receiver, ITypeSymbol type)
        {
            if (!Inherits || code == null || !(type is INamedTypeSymbol added) || !IsIdentity(added) || BaseIdentity(added) == null && !HasSubclasses(added))
                return null;
            INamedTypeSymbol has = receiver == null || SelfEntity(receiver, code) ? view ?? code.Identity : HeldOf(receiver, code)?.Type;
            if (has == null || !IsIdentity(has) || !Same(Lineage(has).Last(), Lineage(added).Last()))
                return null;
            string top = Lineage(added).Intersect(Lineage(has), SymbolEqualityComparer.Default).Cast<INamedTypeSymbol>().First().Name;
            return RefuseAt(call, "PCS0505", IsUnder(has, added)
                ? $"This entity is {An(has.Name)}, so it already has `{added.Name}`. Change its fields instead."
                : IsUnder(added, has)
                ? $"This entity is already {An(has.Name)}, so it can't become {An(added.Name)}. Spawn {An(added.Name)} and destroy this one, or make `{added.Name}` a separate class that doesn't derive from `{has.Name}`."
                : $"This entity is {An(has.Name)}, so `{added.Name}` can't be added: both derive from `{top}`. Spawn another entity for `{added.Name}`, or make a class with what both need.");
        }

        // ---- Regions: one copy of a body for each set of classes it resolves the same way for ----

        sealed class ClassRegion
        {
            public INamedTypeSymbol Root;
            public readonly List<INamedTypeSymbol> Without = new List<INamedTypeSymbol>();
        }

        // The class the body being lowered runs for, where it isn't its own class's: a region's root, a view.
        INamedTypeSymbol view;
        // ...and the region an entry is being lowered for.
        ClassRegion classRegion;

        // The slots of the open calls a body makes on its own entity, run for `root`'s entities, and of the calls the
        // bodies those run make.
        IEnumerable<IMethodSymbol> OpenSlots(Facts f, INamedTypeSymbol root, HashSet<IMethodSymbol> seen)
        {
            if (f == null || !seen.Add(f.Method))
                yield break;
            // ...and of the properties it reads that a class under overrides
            foreach (var getter in OwnGetters(f))
                yield return Slot(getter);
            foreach (var site in f.Calls)
            {
                if (site.Through != null || site.Looked != null)
                    continue;
                var target = site.Callee;
                if (openSites.ContainsKey(site))
                {
                    yield return Slot(site.Callee);
                    target = Resolve(root, site.Callee);
                }
                if (facts.TryGetValue(target, out var callee))
                    foreach (var slot in OpenSlots(callee, root, seen))
                        yield return slot;
            }
        }

        readonly Dictionary<IMethodSymbol, List<INamedTypeSymbol>> cutsOf = new Dictionary<IMethodSymbol, List<INamedTypeSymbol>>(SymbolEqualityComparer.Default);

        // The classes under `over` where the calls a body makes on its own entity start resolving otherwise, in the
        // tree's order; none under one of `excluded`, whose entities the body doesn't run for.
        List<INamedTypeSymbol> Cuts(Facts f, INamedTypeSymbol over, List<INamedTypeSymbol> excluded)
        {
            var cuts = new List<INamedTypeSymbol>();
            if (!AnyOpen || f == null)
                return cuts;
            for (bool more = true; more;)
            {
                more = false;
                foreach (var root in new[] { over }.Concat(cuts).ToList())
                    foreach (var slot in OpenSlots(f, root, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default)).Distinct<IMethodSymbol>(SymbolEqualityComparer.Default).ToList())
                        foreach (var c in Overriders(slot, root))
                            if (!cuts.Any(x => Same(x, c)) && !excluded.Any(x => IsUnder(c, x)))
                            {
                                cuts.Add(c);
                                more = true;
                            }
            }
            var order = Subtree(over);
            return cuts.OrderBy(c => order.FindIndex(o => Same(o, c))).ToList();
        }

        // A function's cuts, under its own class.
        List<INamedTypeSymbol> CutsOf(IMethodSymbol method)
        {
            method = method.OriginalDefinition;
            if (!cutsOf.TryGetValue(method, out var cuts))
                cutsOf[method] = cuts = Cuts(Known(method), method.ContainingType, new List<INamedTypeSymbol>());
            return cuts;
        }

        // The view a function is compiled in where it runs for `root`'s entities: the nearest class at or above the
        // root where its calls start resolving as they do there, or its own class.
        INamedTypeSymbol ViewOf(IMethodSymbol method, INamedTypeSymbol root)
        {
            var own = method.ContainingType;
            if (root == null || !IsUnder(root, own))
                return own;
            var cuts = CutsOf(method);
            if (cuts.Count == 0)
                return own;
            foreach (var at in Lineage(root))
                if (Same(at, own) || cuts.Any(c => Same(c, at)))
                    return at;
            return own;
        }

        // The regions an entry runs in, where it runs in more than its class's whole subtree: each that some class
        // that can be made is in. Null where there's one, as written.
        List<ClassRegion> Regions(IMethodSymbol method)
        {
            if (!Inherits || method.IsStatic || !IsIdentity(method.ContainingType) || !HasSubclasses(method.ContainingType))
                return null;
            var own = method.ContainingType;
            var f = Known(method);
            if (f == null)
                return null;
            var excluded = Overridable(method) ? Overriders(method, own) : new List<INamedTypeSymbol>();
            var cuts = Cuts(f, own, excluded);
            if (excluded.Count == 0 && cuts.Count == 0)
                return null;
            var roots = new List<INamedTypeSymbol> { own };
            roots.AddRange(cuts);
            var bounds = excluded.Concat(cuts).ToList();
            var regions = new List<ClassRegion>();
            foreach (var root in roots)
            {
                var r = new ClassRegion { Root = root };
                foreach (var b in bounds)
                    if (!Same(b, root) && Lineage(b).Skip(1).FirstOrDefault(a => roots.Any(x => Same(x, a))) is INamedTypeSymbol above && Same(above, root)
                        && !r.Without.Any(w => IsUnder(b, w)))
                        r.Without.Add(b);
                if (Subtree(root).Any(c => !c.IsAbstract && !r.Without.Any(w => IsUnder(c, w)) && !(cuts.Any(x => !Same(x, root) && IsUnder(c, x) && IsUnder(x, root)))))
                    regions.Add(r);
            }
            return regions;
        }

        // The name a method has where it's compiled for `root`'s entities: its own in its class, else the root's name
        // with the method's (`AuraWeapon_Tick`: the base's Tick as it runs for an AuraWeapon), or, where the root or a
        // class between it and the method's declares a member of that name, both classes' (`Unit_TakeDamage_Harvester`).
        string ViewNameFor(IMethodSymbol method, INamedTypeSymbol root)
        {
            if (root == null || Same(root, method.ContainingType))
                return PurrName(method);
            string of = NameAmong(root, Subtree(method.ContainingType));
            foreach (var at in Lineage(root))
            {
                if (Same(at, method.ContainingType))
                    break;
                if (at.GetMembers(NameSaid(method)).Any())
                    return PurrName(method) + "_" + of;
            }
            return of + "_" + NameSaid(method);
        }

        // A class's name in the names made of it, with its namespace where another of `classes` has the name: `Zoo_Cat_Tick`
        static string NameAmong(INamedTypeSymbol type, IEnumerable<INamedTypeSymbol> classes) =>
            classes.Any(other => other.Name == type.Name && !Same(other, type)) ? type.ToDisplayString().Replace('.', '_') : type.Name;

        // Each region's own entry: the Purr Entry writes, once for each, with its name and filters. False where the
        // entry runs in one region, as written.
        bool EntryRegions(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind)
        {
            if (classRegion != null || !(Regions(method) is List<ClassRegion> regions))
                return false;
            foreach (var r in regions)
            {
                classRegion = r;
                view = r.Root;
                viewed = method.OriginalDefinition;
                viewedName = ViewNameFor(method, r.Root);
                Entry(syntax, method, kind);
                Unview();
            }
            classRegion = null;
            view = null;
            viewed = null;
            viewedName = null;
            return true;
        }

        // A region's filters: its root, which a region below the method's class says, and the classes under it that
        // are regions of their own or run an override of their own.
        IEnumerable<string> RegionFilters()
        {
            if (classRegion == null)
                yield break;
            if (code != null && code.Self != null && !Same(classRegion.Root, code.Self.Type))
                yield return "with " + ComponentName(classRegion.Root);
            foreach (var w in classRegion.Without)
                yield return "without " + ComponentName(w);
        }

        // ---- Views: what a body reads where its properties resolve for one class ----

        // A body's components as Facts.Study left them, while it's lowered in a view: those the properties a class under
        // overrides are read from there are added for the lowering, and taken back after it. (What its calls reach is purrc's
        // to work out, whichever bodies they run: `given`.)
        sealed class Saved
        {
            public Facts F;
            public Access Self;
            public List<(Access Use, bool Needed)> Components;
            public HashSet<string> Taken;
        }

        Saved viewing;

        // Takes back what the view added: before the next body, and once the lowering is done.
        void Unview()
        {
            if (viewing == null)
                return;
            var f = viewing.F;
            f.Self.Use = viewing.Self;
            f.Components.RemoveRange(viewing.Components.Count, f.Components.Count - viewing.Components.Count);
            for (int i = 0; i < f.Components.Count; i++)
                (f.Components[i].Use, f.Components[i].Needed) = viewing.Components[i];
            f.Taken = viewing.Taken;
            viewing = null;
        }

        // Begin's: the body about to be lowered, in the view it's lowered in (its own class's where none is said).
        void Viewed(Facts f)
        {
            if (f?.Self == null || f.Identity == null || !PropertiesOverridden)
                return;
            // (one that is a function is handed what it reads, as a method is)
            var read = OwnGetters(f).Select(getter => Resolve(view ?? f.Identity, getter)).Where(m => m != null && !m.IsAbstract && !IsFunctionProperty((IPropertySymbol)m.AssociatedSymbol)).ToList();
            if (read.Count == 0)
                return;
            viewing = new Saved { F = f, Self = f.Self.Use, Components = f.Components.Select(b => (b.Use, b.Needed)).ToList(), Taken = new HashSet<string>(f.Taken, StringComparer.Ordinal) };
            foreach (var getter in read)
            {
                if (Same(getter.ContainingType, f.Self.Type))
                {
                    f.Self.Use = Max(f.Self.Use, Access.Read);
                    continue;
                }
                var bound = f.Find(getter.ContainingType);
                if (bound == null)
                {
                    bound = f.Bind(getter.ContainingType, true, f.Code, f.Method);
                    bound.Name = Taking(f, Camel(getter.ContainingType.Name));
                }
                bound.Use = Max(bound.Use, Access.Read);
            }
        }

        static string Taking(Facts f, string wanted)
        {
            string name = wanted;
            for (int n = 2; IsLanguages(name) || f.Taken.Contains(name); n++)
                name = wanted + n;
            f.Taken.Add(name);
            return name;
        }

        // Whether `it` is so of a body where it runs for `root`'s entities, or of one it calls for its own entity there.
        // (Its facts have what the calls that run one body reach, but which body an open call runs is the entity's.)
        // `handed`: the ones it calls on a component a function is handed too, which is any entity's.
        bool RunsAny(Facts f, INamedTypeSymbol root, Func<Facts, bool> it, HashSet<IMethodSymbol> seen, bool handed) =>
            f != null && seen.Add(f.Method) && (it(f)
                || openSites.Count > 0 && f.Calls.Any(site => site.Through == null && site.Looked == null && (handed || f.Entry || site.Receiver?.Parameter == null)
                    && RunsAny(Known(openSites.ContainsKey(site) ? Resolve(root, site.Callee) : site.Callee), root, it, seen, handed)));

        // ...of the code being lowered, for the entities it's lowered for
        bool RunsAny(Func<Facts, bool> it, bool handed = false) =>
            RunsAny(code, view ?? code.Identity, it, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default), handed);

        bool MovesItself => RunsAny(f => f.Transform == Access.Write);

        // Whether the code changes something through the World (asked at each test)
        bool ChangesWorld
        {
            get
            {
                if (changesWorld.Of != code || !Same(changesWorld.For, view))
                    changesWorld = (code, view, RunsAny(f => f.World == Access.Write && (f == code || f.WorldParameter == null), handed: true));
                return changesWorld.Is;
            }
        }

        (Facts Of, INamedTypeSymbol For, bool Is) changesWorld;

        // ---- Functions compiled again for a view, and the bodies `base.M()` calls ----

        readonly Queue<(IMethodSymbol Method, INamedTypeSymbol View, bool Body)> viewQueue = new Queue<(IMethodSymbol, INamedTypeSymbol, bool)>();
        readonly HashSet<string> viewsQueued = new HashSet<string>(StringComparer.Ordinal);
        readonly Queue<Dispatcher> dispatchQueue = new Queue<Dispatcher>();

        void Want(IMethodSymbol method, INamedTypeSymbol at, bool body)
        {
            string key = (body ? "body " : "") + method.ToDisplayString() + " for " + at.ToDisplayString();
            if (viewsQueued.Add(key))
                viewQueue.Enqueue((method.OriginalDefinition, at, body));
        }

        // Run's: lowers what's waiting, one at a time. False where nothing is.
        bool LowerViews()
        {
            if (dispatchQueue.Count > 0)
            {
                WriteDispatcher(dispatchQueue.Dequeue());
                return true;
            }
            if (propertyQueue.Count > 0)
            {
                WritePropertyDispatcher(propertyQueue.Dequeue());
                return true;
            }
            if (WriteInterfaceTest())
                return true;
            if (WriteRaises()) // A C# event's raise (Identity.Events)
                return true;
            if (viewQueue.Count == 0)
            {
                Unview();
                return false;
            }
            var (method, at, body) = viewQueue.Dequeue();
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            var getter = method.AssociatedSymbol is IPropertySymbol property ? GetterOf(property) : null; // (Identity.Properties)
            if (syntax == null && getter == null)
                return true;
            model = ModelOf((syntax ?? getter).SyntaxTree);
            view = at;
            viewed = method;
            viewedName = body ? BodyName(method, at) : ViewNameFor(method, at);
            if (body)
                BaseBody(syntax, method);
            else if (syntax != null)
                Function(syntax, method);
            else
                Getter(getter, method);
            Unview();
            view = null;
            viewed = null;
            viewedName = null;
            return true;
        }

        // The function a method Purr runs is compiled as where an override calls it with `base.`
        string BodyName(IMethodSymbol method, INamedTypeSymbol at) => ViewNameFor(method, at) + "_base";

        // A method Purr runs as a function of one entity, for `base.M()` in an override, with its parameters as written.
        void BaseBody(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            Begin(syntax, "function");
            var f = code;
            if (f == null)
                return;
            var given = new List<string>();
            Hidden(f, given, "Entity " + f.EntityName);
            Declare(method, syntax, syntax.Identifier);
            identityNames.Add(viewedName);
            Line(0, $"// `{method.ContainingType.Name}.{method.Name}` as a function, for `base.{method.Name}(...)` in an override");
            CoroutineMark(syntax, method);
            Line(0, (IsWaiting(method) ? "async " : "") + "void " + viewedName + "(" + Parameters(method.Parameters, syntax) + ")" + Given(given));
            bool heard = f.Heard;
            f.Heard = true; // Its entity is `self`: there's no `this` in a function
            try
            {
                Body(syntax, 0);
            }
            finally
            {
                f.Heard = heard;
            }
        }

        // ---- Calls ----

        // IdentityCall's: a call of an identity's method where a class is under another. On the code's own entity it is
        // the body that runs for the class the code is compiled for (a region's, a view's); `base.M()` the body it
        // names; through a reference, a function that tests the entity (Dispatch). Null where nothing differs from
        // a game with no class under another.
        string InheritedCall(InvocationExpressionSyntax call, IMethodSymbol method, IMethodSymbol original, ExpressionSyntax receiver)
        {
            if (!Inherits || code == null || original.IsStatic || !IsIdentity(original.ContainingType))
                return null;
            bool baseCall = IsBaseCall(call);
            // A component the code is handed, of a class in no tree, is called as in a game with none (Identity.Entities, Handed)
            if (receiver != null && !IsThisOrBase(receiver) && BoundOf(receiver, code) is Bound handed && HandedComponent(code, handed))
                return HandedLineageRefused(call, original, handed, receiver);
            bool own = receiver == null || IsThisOrBase(receiver) || BoundOf(receiver, code) != null;
            if (!own)
                return null; // Through a reference: ThroughCall's
            var at = view ?? code.Identity;
            var target = baseCall ? original : Resolve(at, original);
            if (!baseCall && PicksItsOwn && !Entries.Any(k => Has(target, k)) && TurnsOnClass(original, at))
            {
                var d = DispatcherOf(original, at);
                return Standing(call, Dispatched(d) + "(" + string.Join(", ", CallArguments(call, method, d)) + ")");
            }
            if (target.IsAbstract)
                return RefuseAt(call, "PCS0501", $"`{original.Name}` is abstract, and no class this runs for overrides it. Override it in a class that derives from `{original.ContainingType.Name}` (`{OverrideOf(original)} {{ ... }}`), or give it a body and make it `virtual`.");
            bool entry = Entries.Any(k => Has(target, k));
            if (!baseCall && entry)
                return null; // Said where calls of what Purr runs are
            var callee = Known(target);
            if (callee == null && !IsHalf(target))
                return RefuseAt(call, "PCS0513", $"`{original.Name}` has no code the simulation can run.");
            if (callee == null)
            {
                Reach(target); // (Its body is in another place, which is said there: Lowerer.Parts.cs)
                return "default";
            }
            if (entry && (callee.Filters.Count > 0 || callee.Candidates.Values.Any(c => c.Leading) || callee.Heard))
                return RefuseAt(call, "PCS0501", $"`base.{original.Name}()` can't run `{original.ContainingType.Name}.{original.Name}`, because it chooses which entities it runs for, or loops over FindAll. Move its code into a method that both `{original.Name}`s call.");
            return Called(OwnBody(target, entry), callee, CallArguments(call, target), call);
        }

        // The function a body of the code's own entity's is for the class the code is compiled for, which is written
        string OwnBody(IMethodSymbol target, bool entry = false)
        {
            var v = ViewOf(target, view ?? code.Identity);
            LowerFor(target, v, entry);
            string name = entry ? BodyName(target, v) : ViewNameFor(target, v), of = SpaceOf(target);
            return of.Length == 0 || of == space ? name : of + "." + name;
        }

        // A body is lowered as its class has it, and once more for a class under that where it isn't the same there
        void LowerFor(IMethodSymbol body, INamedTypeSymbol at, bool entry = false)
        {
            if (entry || !Same(at, body.ContainingType))
                Want(body, at, entry);
            else
                Reach(body);
        }

        // ---- Through a reference: a function that tests the entity ----

        sealed class Case
        {
            public INamedTypeSymbol Root;       // What the test asks the entity to have (none for the last)
            public IMethodSymbol Target;
            public INamedTypeSymbol View;
            public string Name;
        }

        sealed class Dispatcher
        {
            public IMethodSymbol Method;        // The method called, as C# names it
            public INamedTypeSymbol Over;       // The class the reference names
            public string Name;
            public readonly List<Case> Cases = new List<Case>();
            public string MovesBy;              // The first case's class whose body moves its transform (Identity.Entities)
            // The parameters of an identity's type it takes as that entity, though the method called takes its component:
            // a body it may run uses it as one, or needs its entity (`HandedOn`)
            public readonly HashSet<int> Whole = new HashSet<int>();
        }

        readonly Dictionary<string, Dispatcher> dispatchers = new Dictionary<string, Dispatcher>(StringComparer.Ordinal);

        // Whether a call of `original` through a reference to an `over` goes through such a function: it may run
        // more than one body, or the body it runs is another class's, or reaches components of classes above its own.
        bool Dispatches(IMethodSymbol original, INamedTypeSymbol over)
        {
            if (!Inherits || over == null || original.IsStatic || !IsIdentity(original.ContainingType))
                return false;
            var target = Resolve(over, original);
            if (TurnsOnClass(original, over) || !Same(target.ContainingType, over) || !Same(target, original.OriginalDefinition))
                return true;
            return facts.TryGetValue(target, out var body) && body.Self != null
                && body.Components.Any(b => b.Parameter == null && b.Use != Access.None && IsAbove(b.Type, body.Self.Type));
        }

        // Whether the entity's own class, one under `over`, may have another body for `original`, or for something the body uses
        bool TurnsOnClass(IMethodSymbol original, INamedTypeSymbol over) => IsOpen(original, over) || UsesOverridden(Resolve(over, original), over);

        // ...and whether every entity with an `over` runs the body as it is in its own class, which no class between changes either
        bool RunsAsWritten(IMethodSymbol body, INamedTypeSymbol over) =>
            !TurnsOnClass(body, over) && Same(Resolve(over, body), body.OriginalDefinition) && Same(ViewOf(body, over), body.ContainingType);

        bool UsesOverridden(IMethodSymbol body, INamedTypeSymbol over) =>
            facts.TryGetValue(body.OriginalDefinition, out var known) && known.Self != null && Cuts(known, over, new List<INamedTypeSymbol>()).Count > 0;

        // What the function that picks a member's body for an entity of `over` is called, which no member of `over` is
        static string AnyName(INamedTypeSymbol over, string member)
        {
            string name = member + "_any";
            while (Lineage(over).Append(over).Any(type => type.GetMembers(name).Length > 0)) // (An interface is of no lineage)
                name += "_";
            return over.Name + "_" + name;
        }

        Dispatcher DispatcherOf(IMethodSymbol original, INamedTypeSymbol over)
        {
            original = original.OriginalDefinition;
            string key = original.ToDisplayString() + " through " + over.ToDisplayString();
            if (dispatchers.TryGetValue(key, out var made))
                return made;
            var d = new Dispatcher { Method = original, Over = over, Name = AnyName(over, NameSaid(original)) };
            dispatchers[key] = d;
            d.Cases.AddRange(CasesOf(original, over));
            Settle(d);
            return d;
        }

        // The bodies a call of `original` through a reference to an `over` may run, a case for each region, deepest first.
        List<Case> CasesOf(IMethodSymbol original, INamedTypeSymbol over)
        {
            original = original.OriginalDefinition;
            var cases = new List<Case>();
            // The roots: the class named, the classes under it that override the method, and those where a body's own
            // calls start resolving otherwise
            var roots = new List<INamedTypeSymbol> { over };
            for (bool more = true; more;)
            {
                more = false;
                foreach (var root in roots.ToList())
                {
                    var target = Resolve(root, original);
                    var adds = Overriders(original, root).Concat(target.IsAbstract ? Enumerable.Empty<INamedTypeSymbol>() : Cuts(Known(target), root, new List<INamedTypeSymbol>()));
                    foreach (var c in adds)
                        if (!roots.Any(r => Same(r, c)))
                        {
                            roots.Add(c);
                            more = true;
                        }
                }
            }
            // Deepest first: the first test an entity passes is its region's
            var order = Subtree(over);
            foreach (var root in roots.OrderByDescending(r => Lineage(r).Count()).ThenBy(r => order.FindIndex(o => Same(o, r))))
            {
                // A region nothing that can be made is in is no case
                var below = roots.Where(r => !Same(r, root) && IsUnder(r, root)).ToList();
                if (!Subtree(root).Any(c => !c.IsAbstract && !below.Any(b => IsUnder(c, b))))
                    continue;
                var target = Resolve(root, original);
                if (target.IsAbstract)
                    continue;
                var v = ViewOf(target, root);
                cases.Add(new Case { Root = root, Target = target, View = v, Name = ViewNameFor(target, v) });
            }
            return cases;
        }

        // The bodies a dispatcher runs are the simulation's, and it is queued to be written.
        void Settle(Dispatcher d)
        {
            foreach (var c in d.Cases)
            {
                if (!(Known(c.Target) is Facts callee))
                    continue;
                if (RunsAny(callee, c.View, f => f.Transform == Access.Write, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default), handed: false))
                    d.MovesBy ??= c.Target.ContainingType.Name;
                LowerFor(c.Target, c.View);
            }
            foreach (var p in d.Method.Parameters)
                if (HandedWhole(p, d.Cases.Select(c => c.Target)))
                    d.Whole.Add(p.Ordinal);
            dispatchQueue.Enqueue(d);
        }

        // Whether one of these bodies uses the parameter as an entity, or needs its entity, where the method they are
        // called as takes the component
        bool HandedWhole(IParameterSymbol p, IEnumerable<IMethodSymbol> bodies) =>
            IsIdentity(p.Type) && !IsReferenceParameter(p) && bodies.Any(body => p.Ordinal < body.Parameters.Length && body.Parameters[p.Ordinal] is IParameterSymbol theirs
                && (IsReferenceParameter(theirs) || HandedParameter(theirs) != null));

        // ThroughCall's: the call, where it goes through such a function. Null where it doesn't.
        string DispatchCall(SyntaxNode call, IMethodSymbol original, Held held, ExpressionSyntax receiver, Func<Dispatcher, IEnumerable<string>> arguments)
        {
            if (held == null || (held.Kind != Hold.Reference && held.Kind != Hold.Found && held.Kind != Hold.Row && held.Kind != Hold.Edited) || held.Transform || !Dispatches(original, held.Type))
                return null;
            // The component an Edit's block has says nothing of its entity's class
            string name = NameSaid(original);
            bool got = original.MethodKind == MethodKind.PropertyGet; // (a property's `get` that is a function: Identity.Properties)
            bool overridden = IsOpen(original, held.Type); // (or something it uses is)
            if (held.Kind == Hold.Edited)
            {
                ReachEach(original, held.Type);
                return RefuseAt(call, "PCS0522", $"`{name}` {(overridden ? "is overridden, so which one runs turns on" : "depends on")} the entity's class, which this Edit can't reach from `{receiver}`. {(got ? "Read" : "Call")} `{name}` on a reference to the entity.");
            }
            if (held.Previous)
                return RefuseAt(call, "PCS0528", $"`{receiver}` is the entity as the tick started, where `{name}` can't be {(got ? "read" : "called")}, because it{(overridden ? "'s overridden" : " depends on the entity's class")}. {(got ? "Read" : "Call")} it on the current entity: `{(receiver is InvocationExpressionSyntax prev && prev.Expression is MemberAccessExpressionSyntax from ? from.Expression : receiver)}.{name}{(got ? "" : "(...)")}`.");
            var d = DispatcherOf(original, held.Type);
            MovedThrough(call, d, name, receiver, true);
            return CallAt(Dispatched(d) + "(" + string.Join(", ", arguments(d)) + ")", held, call, EntityEditing(held));
        }

        // Each body a call that is refused may run is the simulation's all the same: nothing they do is plain C#. Each is
        // lowered for the class it runs for, which may be the one that gives an abstract member its body
        void ReachEach(IMethodSymbol method, INamedTypeSymbol over)
        {
            foreach (var each in Subtree(over).Where(c => !c.IsAbstract))
            {
                var body = Resolve(each, method);
                LowerFor(body, ViewOf(body, each));
            }
        }

        string Dispatched(Dispatcher d)
        {
            var of = SpaceOf(d.Method);
            return of.Length == 0 || of == space ? d.Name : of + "." + d.Name;
        }

        // `void Unit_TakeDamage_any(int amount) given (Entity<Unit> self) = Harvester: Harvester_TakeDamage, Unit_TakeDamage;`:
        // a case for each region the entity may be in, deepest first, and the body that runs there. purrc makes the tests
        // and hands each body that entity's components.
        void WriteDispatcher(Dispatcher d)
        {
            var original = d.Method;
            SyntaxNode syntax = original.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault();
            // A `get` that is a function (Identity.Properties): its property's code, or where that has none (an abstract one's,
            // an interface's) its property
            if (syntax == null && original.MethodKind == MethodKind.PropertyGet && original.AssociatedSymbol is IPropertySymbol got)
                syntax = GetterOf(got) ?? got.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax();
            if (syntax == null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            Begin(syntax, "function");
            code = null;
            From(syntax);
            Into(SpaceOf(original), original);
            names[space + "/" + d.Name] = original;
            if (output.Length > 0)
                output.Append('\n');
            bool task = IsTask(original.ReturnType, out var awaited);
            string gives = original.ReturnsVoid || task && awaited == null ? "void" : TypeOf(original, task ? awaited : original.ReturnType, syntax);
            string returns = !task ? gives : awaited == null ? "Task" : "Task<" + gives + ">";
            string self = "self";
            for (int n = 2; original.Parameters.Any(p => p.Name == self); n++)
                self = "self" + n;
            string parameters = string.Join(", ", original.Parameters.Select(p => DispatchedParameter(d, p, syntax)));
            string given = Given(new[] { SelfOf(d.Over) + " " + self });
            Line(0, $"// `{d.Over.Name}.{NameSaid(original)}` called for an entity: the body that runs for its class");
            if (d.Cases.Count == 0)
            {
                Line(0, returns + " " + d.Name + "(" + parameters + ")" + given);
                Line(0, "{");
                Line(1, returns == "void" ? "return;" : "return default;");
                Line(0, "}");
                return;
            }
            var runs = d.Cases.Select(c => Handing(d, c)).ToList();
            // The last is for the rest. An interface's names its class all the same, since the target's type names none: whose
            // Transform or body it reaches is the schedule's to know
            bool named(int i) => i < d.Cases.Count - 1 || d.Over.TypeKind == TypeKind.Interface;
            Line(0, returns + " " + d.Name + "(" + parameters + ")" + given + " = "
                + string.Join(", ", d.Cases.Select((c, i) => (named(i) ? ComponentName(c.Root) + ": " : "") + runs[i])) + ";");
            for (int i = 0; i < d.Cases.Count; i++)
                WriteHanding(d, d.Cases[i], runs[i], parameters, returns, gives, syntax);
        }

        // An identity a dispatcher takes: the component, to change where a body changes it, or the entity
        string DispatchedParameter(Dispatcher d, IParameterSymbol p, SyntaxNode at)
        {
            if (!IsIdentity(p.Type) || IsReferenceParameter(p))
                return Parameters(new[] { p }, at);
            if (d.Whole.Contains(p.Ordinal))
                return "Entity<" + ComponentName(p.Type) + "> " + p.Name + DefaultArgument(p);
            var use = d.Cases.Where(c => p.Ordinal < c.Target.Parameters.Length).Select(c => BodyBound(c, p)?.Use ?? Access.None).DefaultIfEmpty().Max();
            return (use == Access.Write ? "mut " : use == Access.Read ? "in " : "") + ComponentName(p.Type) + " " + p.Name + DefaultArgument(p);
        }

        // The component a body has of a parameter of the dispatcher's
        Bound BodyBound(Case c, IParameterSymbol p) =>
            Known(c.Target) is Facts callee && callee.Aliases.TryGetValue(c.Target.Parameters[p.Ordinal], out var bound) ? bound : null;

        // The parameters a dispatcher takes as entities that a case's body takes as components
        List<IParameterSymbol> HandedOn(Dispatcher d, Case c) =>
            d.Method.Parameters.Where(p => IsIdentity(p.Type) && p.Ordinal < c.Target.Parameters.Length && (IsReferenceParameter(p) || d.Whole.Contains(p.Ordinal))
                && !IsReferenceParameter(c.Target.Parameters[p.Ordinal])).ToList();

        // A class's property that is its component's own (Identity.Properties), where another class's is a function
        IPropertySymbol OwnOf(Case c) => c.Target.AssociatedSymbol is IPropertySymbol property && !IsFunctionProperty(property) ? property : null;

        // What a case runs: its body, or where that takes a component of what the dispatcher takes as an entity, a function
        // that looks it up, or one that reads its component's own property (WriteHanding)
        string Handing(Dispatcher d, Case c)
        {
            var of = SpaceOf(c.Target);
            return HandedOn(d, c).Count > 0 || OwnOf(c) != null ? d.Name + "_" + NameAmong(c.Root, d.Cases.Select(other => other.Root)) : of.Length == 0 || of == space ? c.Name : of + "." + c.Name;
        }

        // `void IHittable_Hit_any_Crate(Entity<Unit> by) given (World world) { Crate_Hit(world.Get<Unit>(by)); }`
        void WriteHanding(Dispatcher d, Case c, string name, string parameters, string returns, string gives, SyntaxNode at)
        {
            var handed = HandedOn(d, c);
            var property = OwnOf(c);
            if (handed.Count == 0 && property == null)
                return;
            names[space + "/" + name] = c.Target;
            var taken = new HashSet<string>(d.Method.Parameters.Select(p => p.Name), StringComparer.Ordinal);
            string unique(string wanted)
            {
                string made = wanted;
                for (int n = 2; IsLanguages(made) || !taken.Add(made); n++)
                    made = wanted + n;
                return made;
            }
            // `int Animal_Weight_any_Animal() given (Animal animal) { return animal.Weight; }`
            if (property != null)
            {
                string component = unique(Camel(property.ContainingType.Name));
                Line(0, returns + " " + name + "()" + Given(new[] { ComponentName(property.ContainingType) + " " + component }));
                Line(0, "{");
                Line(1, "return " + component + "." + property.Name + ";");
                Line(0, "}");
                return;
            }
            string world = unique("world");
            var edits = new List<string>();
            var passed = new List<string>();
            bool asks = false;
            foreach (var p in d.Method.Parameters)
            {
                if (!handed.Contains(p))
                {
                    passed.Add((p.RefKind == RefKind.Out ? "out " : "") + p.Name);
                    continue;
                }
                var bound = BodyBound(c, p);
                string type = ComponentName(p.Type);
                if (bound == null || bound.Use == Access.None) // A body that reads nothing of it is handed nothing that costs a lookup
                    passed.Add("default");
                else if (bound.Use == Access.Write)
                {
                    string held = unique(Camel(p.Type.Name));
                    edits.Add(world + ".Edit<" + type + ">(" + p.Name + ", " + held + ")");
                    passed.Add(held);
                }
                else
                {
                    asks = true;
                    passed.Add(world + ".Get<" + type + ">(" + p.Name + ")");
                }
                if (HandedParameter(c.Target.Parameters[p.Ordinal]) != null)
                    passed.Add(p.Name);
            }
            var of = SpaceOf(c.Target);
            string call = (of.Length == 0 || of == space ? c.Name : of + "." + c.Name) + "(" + string.Join(", ", passed) + ")";
            bool gone = returns == "void";
            Line(0, returns + " " + name + "(" + parameters + ")" + (edits.Count > 0 ? Given(new[] { "mut World " + world }) : asks ? Given(new[] { "World " + world }) : ""));
            Line(0, "{");
            if (edits.Count == 0)
                Line(1, (gone ? "" : "return ") + call + ";");
            else
            {
                string value = gone ? null : unique("value");
                if (!gone)
                    Line(1, returns + " " + value + " = default;");
                Line(1, string.Join(", ", edits));
                Line(1, "{");
                Line(2, (gone ? "" : value + " = ") + call + ";");
                Line(1, "}");
                if (!gone)
                    Line(1, "return " + value + ";");
            }
            Line(0, "}");
        }

        // ---- `is` and `as` between classes ----

        // `target is Harvester h`: whether the entity a reference names has the class's component, with `h` that
        // reference said to be of the class. `is not Harvester`: whether it hasn't. Null where it's no such test.
        string InheritedPattern(IsPatternExpressionSyntax pattern)
        {
            if (code == null)
                return null;
            bool negated = pattern.Pattern is UnaryPatternSyntax not && not.IsKind(SyntaxKind.NotPattern);
            var inner = negated ? ((UnaryPatternSyntax)pattern.Pattern).Pattern : pattern.Pattern;
            // `target is { } other`: of its own class, whatever that is
            var tested = inner is RecursivePatternSyntax { Type: null, PositionalPatternClause: null } any && !(any.PropertyPatternClause?.Subpatterns.Count > 0)
                ? model.GetTypeInfo(pattern.Expression).Type as INamedTypeSymbol : ClassOf(inner, model);
            if (tested == null)
                return null;
            // C# lets the name of `is not Harvester h` be read only where the test failed: where it is one
            var designation = (inner as DeclarationPatternSyntax)?.Designation ?? (inner as RecursivePatternSyntax)?.Designation;
            if (!(designation is null or SingleVariableDesignationSyntax or DiscardDesignationSyntax))
                return null;
            var named = designation is SingleVariableDesignationSyntax single ? model.GetDeclaredSymbol(single) as ILocalSymbol : null;
            return ClassTest(pattern, pattern.Expression, tested, named, negated);
        }

        // The class a pattern tests for: `Harvester h`, `Harvester`, and in `is not Harvester` the name C# parses as a
        // constant and binds to the type.
        static INamedTypeSymbol ClassOf(PatternSyntax pattern, CachedModel m) => pattern switch
        {
            DeclarationPatternSyntax d => m.GetTypeInfo(d.Type).Type as INamedTypeSymbol,
            TypePatternSyntax t => m.GetTypeInfo(t.Type).Type as INamedTypeSymbol,
            ConstantPatternSyntax c => m.GetSymbolInfo(c.Expression).Symbol as INamedTypeSymbol,
            _ => null,
        };

        // `target is Harvester` and `target as Harvester`. A reference that says a class is no entity where the
        // entity hasn't the class's component, so `as` is the reference said to be of the class, and costs nothing.
        string InheritedAs(BinaryExpressionSyntax b)
        {
            if (code == null || !(model.GetTypeInfo(b.Right).Type is INamedTypeSymbol tested))
                return null;
            if (b.IsKind(SyntaxKind.IsExpression))
                return ClassTest(b, b.Left, tested, null, false);
            if (!IsIdentity(tested) || !(model.GetTypeInfo(b.Left).Type is INamedTypeSymbol over) || !IsIdentity(over) || !(HeldOf(b.Left, code) is Held held))
                return null;
            if (held.Kind == Hold.Own || held.Kind == Hold.Lookup)
                return OwnClassTest(b, tested);
            return SaidToBe(b.Left, tested, EntityOf(held, b.Left));
        }

        // The facts': whether an `is` asks the World what class another entity is.
        bool TestsClass(ExpressionSyntax test, Facts f)
        {
            var m = ModelFor(f);
            ExpressionSyntax e;
            INamedTypeSymbol tested;
            switch (test)
            {
                case BinaryExpressionSyntax b:
                    (e, tested) = (b.Left, m.GetTypeInfo(b.Right).Type as INamedTypeSymbol);
                    break;
                case IsPatternExpressionSyntax p:
                    (e, tested) = (p.Expression, ClassOf(p.Pattern is UnaryPatternSyntax u && u.IsKind(SyntaxKind.NotPattern) ? u.Pattern : p.Pattern, m));
                    break;
                default:
                    return false;
            }
            return tested != null && (IsIdentity(tested) || IsLink(tested)) && HeldOf(e, f) is Held held && held.Kind != Hold.Own && held.Kind != Hold.Lookup;
        }

        string ClassTest(SyntaxNode at, ExpressionSyntax e, INamedTypeSymbol tested, ILocalSymbol named, bool negated)
        {
            if (tested == null || !(model.GetTypeInfo(e).Type is INamedTypeSymbol over) || !(IsIdentity(tested) && IsIdentity(over) || IsLink(tested) && Same(tested, over)) || !(HeldOf(e, code) is Held held))
                return null; // (what an agent's link is of, `data.owner is NavMeshLink`, is tested as a class: Unity.Links)
            if (held.Kind == Hold.Own || held.Kind == Hold.Lookup)
                return OwnClassTest(at, tested);
            string entity = EntityOf(held, e);
            (string First, string Name)? kept = null;
            if (named != null)
                kept = NameKept(at, e, named, SaidToBe(e, tested, entity));
            // A class at or above the reference's own is had by every entity it names: whether there is one
            bool there = Same(tested, over) || IsAbove(tested, over);
            if (there && kept == null)
                return IsThere(e, !negated);
            var asked = new Held { Kind = Hold.Reference, Type = tested, Variable = held.Variable, Entity = held.Entity, Previous = held.Previous };
            if (!held.Previous)
                ReadsWhatItChanges(at, asked, true);
            string has = TheWorld(at) + (held.Previous ? ".HasPrevious<" : ".Has<") + ComponentName(there ? over : tested) + ">(" + (kept?.Name ?? entity) + ")";
            return KeptTest(kept, has, negated, at);
        }

        // ---- Properties a class under overrides ----
        //
        // Each override is its own class's component property (Identity.Properties): one that reads that class's
        // fields alone. A read of the property on the code's own entity is the one of the class the code is compiled
        // for (a region's, a view's), which the regions are cut by as by a call; one through a reference whose class
        // has overrides under it goes through a function that tests the entity. Where some class's is a function (one that
        // reaches a class above its own, a Transform), it is picked as a method's body is.

        // Whether any identity's property overrides another's: nothing below does anything where none does.
        bool? propertiesOverridden;

        bool PropertiesOverridden => propertiesOverridden ??= Inherits && Subclasses.Values.SelectMany(l => l)
            .Any(c => c.GetMembers().OfType<IPropertySymbol>().Any(p => p.IsOverride));

        // Views are made where an open call or a property a class under overrides may be met.
        bool AnyOpen => openSites.Count > 0 || PropertiesOverridden;

        static bool OverridableProperty(ISymbol symbol) =>
            symbol is IPropertySymbol p && !p.IsStatic && p.GetMethod != null && (p.IsVirtual || p.IsAbstract || p.IsOverride) && IsIdentity(p.ContainingType);

        // The property a read of `property` gives for an entity of `type`: its class's override, or the nearest above.
        static IPropertySymbol ResolveProperty(INamedTypeSymbol type, IPropertySymbol property) =>
            (Resolve(type, property.GetMethod.OriginalDefinition).AssociatedSymbol as IPropertySymbol)?.OriginalDefinition ?? property.OriginalDefinition;

        readonly Dictionary<IMethodSymbol, List<IMethodSymbol>> ownGetters = new Dictionary<IMethodSymbol, List<IMethodSymbol>>(SymbolEqualityComparer.Default);

        // The getters of the properties a body reads of its own entity that may be overridden (`base.P` names its own).
        List<IMethodSymbol> OwnGetters(Facts f)
        {
            if (ownGetters.TryGetValue(f.Method, out var known))
                return known;
            var list = new List<IMethodSymbol>();
            ownGetters[f.Method] = list;
            var body = f.Method.MethodKind == MethodKind.PropertyGet ? f.Accessor : f.Syntax; // (a `get` that is a function: Identity.Properties)
            if (!PropertiesOverridden || body == null || f.Identity == null)
                return list;
            foreach (var name in body.Under<SimpleNameSyntax>())
            {
                if (!(f.Model.GetSymbolInfo(name).Symbol is IPropertySymbol property) || !OverridableProperty(property))
                    continue;
                var receiver = name.Parent is MemberAccessExpressionSyntax m && m.Name == name ? m.Expression : name.Parent is MemberBindingExpressionSyntax asked ? AskedOf(asked) : null;
                if (receiver != null && (receiver is BaseExpressionSyntax || !(HeldOf(receiver, f) is Held held) || held.Kind != Hold.Own && held.Kind != Hold.Lookup || AskedFor(held, f)))
                    continue;
                if (!list.Any(g => Same(g, property.GetMethod.OriginalDefinition)))
                    list.Add(property.GetMethod.OriginalDefinition);
            }
            return list;
        }

        // Identity's plain-code check: an accessor of a property that may be overridden and is refused where the
        // simulation reads it (PCS0517 says what to write there) is no plain C# of its own to warn of.
        bool RefusedOverridable(IMethodSymbol accessor) =>
            Inherits && accessor.AssociatedSymbol is IPropertySymbol property && OverridableProperty(property) && NotOwn(property) != null;

        // Identity.Properties': why a property that may be overridden can't be its component's own. Null where it can.
        string OverriddenWhy(IPropertySymbol property)
        {
            if (!Inherits)
                return property.IsAbstract ? "is abstract, and no class overrides it" : null;
            if (property.IsAbstract)
                return "is abstract, so each class has its own code for it";
            if (property.SetMethod != null)
                return $"is {(property.IsOverride ? "an override" : "virtual")} and has a `set`, which isn't supported in simulated code";
            return null;
        }

        // ...and why one reaches beyond its own class's fields: a field of a class above (another component), or a
        // property or method that a class under it overrides. Null where it doesn't. A method is handed the first and
        // written again for that class where it's the second, and a `get` alone is a function, so it is too.
        string AboveRead(IPropertySymbol property, PropertyDeclarationSyntax syntax, CachedModel m)
        {
            if (!Inherits)
                return null;
            var type = property.ContainingType;
            foreach (var (body, _) in AccessorsOf(syntax))
                foreach (var name in body.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                {
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    var runs = symbol as IMethodSymbol ?? (symbol as IPropertySymbol)?.GetMethod;
                    bool own = name.Parent is MemberAccessExpressionSyntax of && of.Name == name ? Strip(of.Expression) is ThisExpressionSyntax : !(name.Parent is MemberBindingExpressionSyntax or NameColonSyntax);
                    if (own && runs != null && IsOpen(runs, type))
                        return $"{(symbol is IMethodSymbol ? "calls" : "reads")} `{symbol.Name}`, which a class derived from `{type.Name}` overrides";
                    if ((symbol is IFieldSymbol || symbol is IPropertySymbol) && !symbol.IsStatic && IsAbove(symbol.ContainingType, type))
                        return $"reads `{symbol.Name}`, {(symbol is IPropertySymbol ? "a property" : "a field")} of the base class `{symbol.ContainingType.Name}`";
                }
            return null;
        }

        // Identity.Properties': a property that is read, and every override of it, is written into its component.
        IEnumerable<IPropertySymbol> PropertyOverrides(IPropertySymbol property)
        {
            if (!Inherits || !OverridableProperty(property))
                yield break;
            var slot = Slot(property.GetMethod.OriginalDefinition);
            foreach (var c in Subtree(Slot(property.GetMethod).ContainingType).Skip(1))
                if (Declared(c, slot) is IMethodSymbol getter && getter.IsOverride && getter.AssociatedSymbol is IPropertySymbol over)
                    yield return over.OriginalDefinition;
        }

        // A component of another class than the code's own that the code's entity may lack: a local TryGetComponent gives, or
        // `GetComponent<Dog>()` with a test
        static bool AskedFor(Held held, Facts f) =>
            held != null && (held.Kind == Hold.Lookup || held.Kind == Hold.Own && held.Bound == null) && !IsSelfOf(f, held.Type);

        // A read of such a property, as Identity.Code names it: on the code's own entity, the property of the class
        // it's compiled for; through a reference or a row, of the class the entity is. Null where it is none.
        string InheritedProperty(SyntaxNode at, ISymbol symbol, ExpressionSyntax receiver, Held held)
        {
            if (!PropertiesOverridden || code == null || !OverridableProperty(symbol) || IsChanged((ExpressionSyntax)at))
                return null;
            var property = (IPropertySymbol)symbol;
            if (receiver is BaseExpressionSyntax)
                return null; // `base.P`: the property it names
            // A component of another class that the entity may lack is read through the World, of the class it is there: but
            // for a property which that component has itself, and no class under it another
            if (AskedFor(held, code))
            {
                if (!IsOpen(property.GetMethod.OriginalDefinition, held.Type) && Same(ResolveProperty(held.Type, property).ContainingType, held.Type))
                    return null;
                held = new Held { Kind = Hold.Reference, Type = held.Type, Entity = receiver, OfOwn = true };
            }
            if (held == null || held.Kind == Hold.Own || held.Kind == Hold.Lookup)
            {
                if (PicksItsOwn && IsOpen(property.GetMethod.OriginalDefinition, code.Identity))
                    return PickedAsMethod(at, PropertyCasesOf(property, code.Identity), out var unread) ? unread ?? Standing(at, Dispatched(DispatcherOf(property.GetMethod, code.Identity)) + "()")
                        : DispatchedRead(PropertyDispatcherOf(property, code.Identity, false));
                var read = ResolveProperty(view ?? code.Identity, property);
                if (read.IsAbstract)
                    return RefuseAt(at, "PCS0501", $"`{property.Name}` is abstract, and no class this runs for overrides it. Override it in a class that derives from `{read.ContainingType.Name}` (`{OverrideOf(property)} => ...;`), or give it code and make it `virtual`.");
                return IdentityField(at, read, OwnerName(read.ContainingType));
            }
            if (held.Transform || held.Kind == Hold.Edited || receiver == null)
                return null;
            var over = held.Type;
            var getter = property.GetMethod.OriginalDefinition;
            if (!IsOpen(getter, over))
            {
                var read = ResolveProperty(over, property);
                return read.IsAbstract || !(at is MemberAccessExpressionSyntax m) ? null : HeldField(m, read, Rebase(held, read.ContainingType, code) ?? NotOnRow(m, held, read.ContainingType));
            }
            if (PickedAsMethod(at, PropertyCasesOf(property, over), out var refused))
                return refused ?? ThroughCall(at, getter, Known(getter), held, receiver, _ => Enumerable.Empty<string>());
            var d = PropertyDispatcherOf(property, over, held.Previous);
            string entity = SaidToBe(held.Kind == Hold.Reference ? held.Entity : receiver, over, EntityOf(held, receiver));
            return "(" + DispatchedRead(d) + At(entity) + ")";
        }

        // Whether a property read of an entity is a function for some class it may be. `refused`: one of them can't be read
        // here, which is said
        bool PickedAsMethod(SyntaxNode at, List<(INamedTypeSymbol Root, IPropertySymbol Read)> cases, out string refused)
        {
            refused = null;
            foreach (var (_, read) in cases)
                if (HasCode(read) && !IsOwnProperty(read) && !identitiesRefused.Contains(read.ContainingType))
                    refused ??= GetRefused(at, read);
            return refused != null || cases.Any(c => IsFunctionProperty(c.Read));
        }

        string DispatchedRead(PropertyDispatcher d)
        {
            var of = SpaceOf(d.Property);
            return (of.Length == 0 || of == space ? d.Name : of + "." + d.Name) + "()";
        }

        // Facts': whether a property read here is a function for some class the entity may be (Identity.Properties): one under
        // the class it's read of, or one that implements the interface.
        bool FunctionUnder(IPropertySymbol property, ExpressionSyntax receiver, Facts f)
        {
            if (property.IsStatic || property.GetMethod == null)
                return false;
            if (IsSimulatedInterface(property.ContainingType))
                return InterfaceProperties(property).Any(IsFunctionProperty);
            if (!PropertiesOverridden || !OverridableProperty(property) || receiver != null && Strip(receiver) is BaseExpressionSyntax)
                return false;
            var over = receiver == null || Strip(receiver) is ThisExpressionSyntax ? f.Identity : f.Model.GetTypeInfo(Strip(receiver)).Type as INamedTypeSymbol;
            return over != null && IsIdentity(over) && Subtree(over).Any(c => IsFunctionProperty(ResolveProperty(c, property)));
        }

        // Facts': a read of such a property through a row of a FindAll asks the World which class the entity is.
        bool OpenPropertyRead(ExpressionSyntax access, Facts f)
        {
            if (!PropertiesOverridden || !(ModelFor(f).GetSymbolInfo(access).Symbol is IPropertySymbol property) || !OverridableProperty(property))
                return false;
            return HeldOf(ReceiverOf(access), f) is Held held && held.Kind != Hold.Own && held.Kind != Hold.Lookup && held.Type != null
                && IsOpen(property.GetMethod.OriginalDefinition, held.Type);
        }

        sealed class PropertyDispatcher
        {
            public IPropertySymbol Property;
            public INamedTypeSymbol Over;
            public bool Previous;
            public string Name;
            public readonly List<(INamedTypeSymbol Root, IPropertySymbol Read)> Cases = new List<(INamedTypeSymbol, IPropertySymbol)>();
        }

        readonly Dictionary<string, PropertyDispatcher> propertyDispatchers = new Dictionary<string, PropertyDispatcher>(StringComparer.Ordinal);
        readonly Queue<PropertyDispatcher> propertyQueue = new Queue<PropertyDispatcher>();

        PropertyDispatcher PropertyDispatcherOf(IPropertySymbol property, INamedTypeSymbol over, bool previous)
        {
            property = property.OriginalDefinition;
            string key = property.ToDisplayString() + " through " + over.ToDisplayString() + (previous ? " previous" : "");
            if (propertyDispatchers.TryGetValue(key, out var made))
                return made;
            var d = new PropertyDispatcher { Property = property, Over = over, Previous = previous, Name = AnyName(over, property.Name + (previous ? "_previous" : "")) };
            propertyDispatchers[key] = d;
            d.Cases.AddRange(PropertyCasesOf(property, over));
            propertyQueue.Enqueue(d);
            return d;
        }

        // The property a read through a reference to an `over` gives, a case for each class under it that overrides
        // it, deepest first.
        List<(INamedTypeSymbol Root, IPropertySymbol Read)> PropertyCasesOf(IPropertySymbol property, INamedTypeSymbol over)
        {
            property = property.OriginalDefinition;
            var cases = new List<(INamedTypeSymbol Root, IPropertySymbol Read)>();
            var getter = property.GetMethod.OriginalDefinition;
            var roots = new List<INamedTypeSymbol> { over };
            roots.AddRange(Overriders(getter, over));
            var order = Subtree(over);
            foreach (var root in roots.OrderByDescending(r => Lineage(r).Count()).ThenBy(r => order.FindIndex(o => Same(o, r))))
            {
                var below = roots.Where(r => !Same(r, root) && IsUnder(r, root)).ToList();
                if (!Subtree(root).Any(c => !c.IsAbstract && !below.Any(b => IsUnder(c, b))))
                    continue;
                var read = ResolveProperty(root, property);
                if (!read.IsAbstract)
                    cases.Add((root, read));
            }
            return cases;
        }

        // `int Unit_MaxHealth_any() given (Entity<Unit> self, World world)`: the property of the entity's class, deepest first.
        void WritePropertyDispatcher(PropertyDispatcher d)
        {
            var syntax = d.Property.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<PropertyDeclarationSyntax>().FirstOrDefault();
            if (syntax == null)
                return;
            model = ModelOf(syntax.SyntaxTree);
            Begin(syntax, "function");
            code = null;
            From(syntax);
            Into(SpaceOf(d.Property), d.Property);
            if (output.Length > 0)
                output.Append('\n');
            string get = d.Previous ? ".GetPrevious<" : ".Get<", has = d.Previous ? ".HasPrevious<" : ".Has<";
            Line(0, $"// `{d.Over.Name}.{d.Property.Name}` read of an entity{(d.Previous ? ", as the tick started" : "")}: the property of its class");
            Line(0, TypeOf(d.Property, d.Property.Type, syntax) + " " + d.Name + "()" + Given(new[] { SelfOf(d.Over) + " self", "World world" }));
            Line(0, "{");
            for (int i = 0; i < d.Cases.Count; i++)
            {
                var (root, read) = d.Cases[i];
                var owner = read.ContainingType;
                string entity = Same(owner, d.Over) ? "self" : "Entity<" + ComponentName(owner) + ">(self)";
                string value = "return world" + get + ComponentName(owner) + ">(" + entity + ")." + read.Name + ";";
                if (i < d.Cases.Count - 1)
                    Line(1, "if (world" + has + ComponentName(root) + ">(self)) " + value);
                else
                    Line(1, value);
            }
            Line(0, "}");
        }

        // `this is Harvester` in a class's own code: refused, with what to write.
        string OwnClassTest(SyntaxNode at, INamedTypeSymbol tested) =>
            RefuseAt(at, "PCS0534", $"A class can't test what its own entity is. Put what {An(tested.Name)} does differently in a virtual method that `{tested.Name}` overrides, and call it here.");
    }
}
