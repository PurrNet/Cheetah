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
                return; // `base.M()` runs the body it names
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

        // What an open call through a reference reaches of that entity: what each body it may run reads and changes of
        // its components, through the World. (An open call on the code's own entity is settled per view.)
        bool ReachTargets(Facts f, CallSite site)
        {
            if (!openSites.TryGetValue(site, out var targets))
                return false;
            bool changed = false;
            if (site.Through == null)
            {
                // Open call on this entity (`ApplyEffect(player)`): per-view components/statics/queries are
                // added in Extend(), while argument mutations & handed-entity needs are settled here.
                foreach (var target in targets)
                {
                    if (!facts.TryGetValue(target, out var callee))
                        continue;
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
                            changed |= Reached(f, passed, use);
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
                if (callee.Time && callee.TimeParameter == null && !f.Time)
                    f.Time = changed = true;
                if (callee.WorldParameter == null)
                    changed |= Raise(ref f.World, callee.World);
                if (callee.PhysicsParameter == null)
                    changed |= Raise(ref f.Physics, callee.Physics);
                if (callee.Physics2DParameter == null)
                    changed |= Raise(ref f.Physics2D, callee.Physics2D);
                if (GodotWrites(callee))
                    changed |= Raise(ref f.World, Access.Write);
                foreach (var kept in callee.Statics)
                {
                    f.Statics.TryGetValue(kept.Key, out var mine);
                    if (kept.Value > mine || !f.Statics.ContainsKey(kept.Key))
                    {
                        f.Statics[kept.Key] = Max(mine, kept.Value);
                        changed = true;
                    }
                }
                if (!callee.Entry && !WaitsFirst(callee.Method))
                {
                    foreach (var query in callee.Queries.Where(q => !f.Queries.Any(mine => SameQuery(mine, q))).ToList())
                    {
                        f.Queries.Add(new FoundQuery { Type = query.Type, Tag = query.Tag, Inactive = query.Inactive, Named = query.Named, Read = query.Read, Changed = query.Changed });
                        changed = true;
                    }
                }
                // ...and through an interface, the components of the class the body is of (Identity.Interfaces)
                if ((through ?? InterfaceHeld(site, target, f)) is Held by)
                    changed |= ReachLineage(f, by, callee);
                // What it is handed, its caller holds, as Reach does for a call that runs one body
                foreach (var argument in site.Arguments)
                {
                    if (argument.Parameter.Ordinal >= target.Parameters.Length || !callee.Aliases.TryGetValue(target.Parameters[argument.Parameter.Ordinal], out var parameter)
                        || IsReferenceParameter(argument.Parameter))
                        continue;
                    var use = Max(parameter.Use, Access.Read);
                    if (argument.Bound != null)
                        changed |= Raise(ref argument.Bound.Use, use);
                    else if (HeldOf(argument.Value, f) is Held passed)
                        changed |= Reached(f, passed, use);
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
            if (callee.Self != null && callee.Self.Use != Access.None)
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

        // A field of a class above the rows' a query holds: refused, with what to write.
        Held NotOnRow(MemberAccessExpressionSyntax m, Held held, INamedTypeSymbol owner)
        {
            RefuseAt(m, "PCS0525", $"`{m.Expression}` only has the fields of `{held.Type.Name}`, and `{m.Name}` is a field of `{owner.Name}`. Loop over `FindAll<{owner.Name}>()`, or read `{m.Expression}.GetComponent<{owner.Name}>().{m.Name}`.");
            return held;
        }

        // The component a member of `owner` names where the code's own class is under it: the binding of that class.
        string OwnerName(INamedTypeSymbol owner) =>
            code?.Self != null && !Same(owner, code.Self.Type) && code.Find(owner) is Bound bound && bound.Name != null ? bound.Name : code?.Self?.Name;

        // A component the code holds of its own entity, or that entity's of the class above it a member is of.
        Bound OnOwner(Facts f, Bound bound, INamedTypeSymbol owner, SyntaxNode at) =>
            bound != null && Inherits && IsAbove(owner, bound.Type) ? f.Bind(owner, true, at, f.Method) : bound;

        // `body.hp = 5;` where `body` is a component of the code's own entity and `hp` a field of a class above it.
        bool OwnerWritten(Facts f, MemberAccessExpressionSyntax access, ISymbol symbol)
        {
            if (!Inherits || !(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic || !(BoundOf(access.Expression, f) is Bound bound)
                || !IsAbove(symbol.ContainingType, bound.Type))
                return false;
            f.Bind(symbol.ContainingType, true, access, f.Method).Use = Access.Write;
            return true;
        }

        // The components an entity of this class needs for what it is, before anything its code says: those of the
        // classes above it, and what each of those needs.
        IEnumerable<Need> LineageNeeds(INamedTypeSymbol identity)
        {
            if (!Inherits || BaseIdentity(identity) == null)
                yield break;
            var at = identity.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ClassDeclarationSyntax>().FirstOrDefault();
            var said = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            foreach (var above in Lineage(identity).Skip(1))
                if (said.Add(above))
                    yield return new Need { Type = above, At = (SyntaxNode)at?.BaseList ?? at };
            foreach (var need in NeedsOf(BaseIdentity(identity), out _))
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
        // what runs every tick is. One that is overridden, or whose code calls on its own entity a method a class
        // under it overrides, is refused with what to write: an event its [On<T>] handles, which runs as each class's.
        bool CommandKept(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            if (!Inherits || method.IsStatic || !IsIdentity(method.ContainingType))
                return true;
            var own = method.ContainingType;
            string send = $"Send an event from it (`this.{EntityWord}.Send(new {method.Name}Sent {{ ... }});`), and override the method that hears it: `[On<{method.Name}Sent>] protected virtual void On{method.Name}({method.Name}Sent sent)` in `{Slot(method).ContainingType.Name}`.";
            if (method.IsOverride || Overridable(method) && Overriders(method, own).Count > 0)
            {
                Report(syntax.Identifier, "PCS0501", $"`{method.Name}` is a [Command], which can't be {(method.IsOverride ? "an override" : "overridden")}. {send}");
                return false;
            }
            var open = OpenSlots(Known(method), own, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default)).FirstOrDefault();
            if (open == null)
                return true;
            var by = Overriders(open, own).First();
            Report(syntax.Identifier, "PCS0501", $"`{method.Name}` is a [Command], so it can't call `{open.Name}`, which `{by.Name}` overrides. {send}");
            return false;
        }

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
        static string ViewNameFor(IMethodSymbol method, INamedTypeSymbol root)
        {
            if (root == null || Same(root, method.ContainingType))
                return PurrName(method);
            foreach (var at in Lineage(root))
            {
                if (Same(at, method.ContainingType))
                    break;
                if (at.GetMembers(method.Name).Any())
                    return PurrName(method) + "_" + root.Name;
            }
            return root.Name + "_" + method.Name;
        }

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

        // ---- Views: what a body is handed where its calls resolve for one class ----

        // A body's facts as Facts.Study left them, while it's lowered in a view: what its open calls reach there is
        // added for the lowering, and taken back after it.
        sealed class Saved
        {
            public Facts F;
            public Access Transform, World, Self, Physics, Physics2D, GodotBody3D, GodotBody2D, GodotChar3D, GodotChar2D, GodotLayers, GodotVehicle;
            public bool Time, Entity, Above;
            public string AboveName, PhysicsName, Physics2DName;
            public int Components, Queries;
            public List<Access> Uses;
            public List<bool> Needed;
            public Dictionary<INamedTypeSymbol, Access> Statics;
            public Dictionary<INamedTypeSymbol, string> StaticsNames;
            public HashSet<string> Taken;
        }

        readonly List<Saved> extended = new List<Saved>();

        sealed class Reach_
        {
            public Access Transform, World, Physics, Physics2D, GodotBody3D, GodotBody2D, GodotChar3D, GodotChar2D, GodotLayers, GodotVehicle;
            public bool Time, Entity, Above;
            public readonly List<(INamedTypeSymbol Type, Access Use, bool Needed, SyntaxNode At, IMethodSymbol By)> Components = new List<(INamedTypeSymbol, Access, bool, SyntaxNode, IMethodSymbol)>();
            public readonly Dictionary<INamedTypeSymbol, Access> Statics = new Dictionary<INamedTypeSymbol, Access>(SymbolEqualityComparer.Default);
            public readonly List<FoundQuery> Queries = new List<FoundQuery>();
            public bool Any => Transform != Access.None || World != Access.None || Physics != Access.None || Physics2D != Access.None
                || GodotBody3D != Access.None || GodotBody2D != Access.None || GodotChar3D != Access.None || GodotChar2D != Access.None || GodotLayers != Access.None || GodotVehicle != Access.None
                || Time || Entity || Above || Components.Count > 0 || Statics.Count > 0 || Queries.Count > 0;
        }

        // What the open calls a body makes reach, where it runs for `root`'s entities: each body they run, in the
        // caller's terms, and what those bodies' own open calls reach.
        void Collect(Facts f, INamedTypeSymbol root, Reach_ into, HashSet<IMethodSymbol> seen)
        {
            if (f == null || !seen.Add(f.Method))
                return;
            // The component each property it reads of its own entity is read from, for these entities
            foreach (var getter in OwnGetters(f))
                if (Resolve(root, getter) is IMethodSymbol read && !read.IsAbstract)
                    into.Components.Add((read.ContainingType, Access.Read, true, f.Syntax, f.Method));
            foreach (var site in f.Calls)
            {
                if (site.Through != null || site.Looked != null)
                    continue;
                if (openSites.ContainsKey(site))
                {
                    var target = Resolve(root, site.Callee);
                    if (!facts.TryGetValue(target, out var callee))
                        continue;
                    Called(callee, into);
                    Collect(callee, root, into, seen);
                }
                else if (facts.TryGetValue(site.Callee, out var callee))
                {
                    Collect(callee, root, into, seen);
                }
            }
        }

        void Called(Facts callee, Reach_ into)
        {
            into.Transform = Max(into.Transform, callee.Transform);
            into.GodotBody3D = Max(into.GodotBody3D, callee.GodotBody3D);
            into.GodotBody2D = Max(into.GodotBody2D, callee.GodotBody2D);
            into.GodotChar3D = Max(into.GodotChar3D, callee.GodotChar3D);
            into.GodotChar2D = Max(into.GodotChar2D, callee.GodotChar2D);
            into.GodotLayers = Max(into.GodotLayers, callee.GodotLayers);
            into.GodotVehicle = Max(into.GodotVehicle, callee.GodotVehicle);
            if (callee.WorldParameter == null)
                into.World = Max(into.World, callee.World);
            if (callee.PhysicsParameter == null)
                into.Physics = Max(into.Physics, callee.Physics);
            if (callee.Physics2DParameter == null)
                into.Physics2D = Max(into.Physics2D, callee.Physics2D);
            into.Time |= callee.Time && callee.TimeParameter == null;
            into.Entity |= callee.Entity;
            into.Above |= callee.AboveHanded;
            if (callee.Self != null && callee.Self.Use != Access.None)
                into.Components.Add((callee.Self.Type, callee.Self.Use, true, callee.Syntax, callee.Method));
            foreach (var need in callee.Components.Where(b => (b.Parameter == null || callee.Entry) && b.Use != Access.None))
                into.Components.Add((need.Type, need.Use, need.Needed, need.At, need.By ?? callee.Method));
            foreach (var kept in callee.Statics)
            {
                into.Statics.TryGetValue(kept.Key, out var cur);
                into.Statics[kept.Key] = Max(cur, kept.Value);
            }
            if (!callee.Entry && !WaitsFirst(callee.Method))
            {
                foreach (var q in callee.Queries)
                    if (!into.Queries.Any(e => SameQuery(e, q)))
                        into.Queries.Add(q);
            }
        }

        // Adds to `f` what its open calls reach for `root`'s entities. Null where they reach nothing it isn't handed.
        Saved Extend(Facts f, INamedTypeSymbol root)
        {
            if (!AnyOpen || f == null || f.Self == null || root == null)
                return null;
            var reach = new Reach_();
            Collect(f, root, reach, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default));
            if (!reach.Any)
                return null;
            var saved = new Saved
            {
                F = f, Transform = f.Transform, World = f.World, Self = f.Self.Use,
                Physics = f.Physics, Physics2D = f.Physics2D, PhysicsName = f.PhysicsName, Physics2DName = f.Physics2DName,
                GodotBody3D = f.GodotBody3D, GodotBody2D = f.GodotBody2D, GodotChar3D = f.GodotChar3D, GodotChar2D = f.GodotChar2D, GodotLayers = f.GodotLayers, GodotVehicle = f.GodotVehicle,
                Time = f.Time, Entity = f.Entity, Above = f.Above, AboveName = f.AboveName,
                Components = f.Components.Count, Queries = f.Queries.Count,
                Uses = f.Components.Select(b => b.Use).ToList(), Needed = f.Components.Select(b => b.Needed).ToList(),
                Statics = new Dictionary<INamedTypeSymbol, Access>(f.Statics, SymbolEqualityComparer.Default),
                StaticsNames = new Dictionary<INamedTypeSymbol, string>(f.StaticsNames, SymbolEqualityComparer.Default),
                Taken = new HashSet<string>(f.Taken, StringComparer.Ordinal),
            };
            f.Transform = Max(f.Transform, reach.Transform);
            f.GodotBody3D = Max(f.GodotBody3D, reach.GodotBody3D);
            f.GodotBody2D = Max(f.GodotBody2D, reach.GodotBody2D);
            f.GodotChar3D = Max(f.GodotChar3D, reach.GodotChar3D);
            f.GodotChar2D = Max(f.GodotChar2D, reach.GodotChar2D);
            f.GodotLayers = Max(f.GodotLayers, reach.GodotLayers);
            f.GodotVehicle = Max(f.GodotVehicle, reach.GodotVehicle);
            if (f.WorldParameter == null)
                f.World = Max(f.World, reach.World);
            if (f.PhysicsParameter == null && reach.Physics != Access.None)
            {
                f.Physics = Max(f.Physics, reach.Physics);
                if (f.PhysicsName == null)
                    f.PhysicsName = Taking(f, "physics");
            }
            if (f.Physics2DParameter == null && reach.Physics2D != Access.None)
            {
                f.Physics2D = Max(f.Physics2D, reach.Physics2D);
                if (f.Physics2DName == null)
                    f.Physics2DName = Taking(f, "physics2D");
            }
            f.Time |= reach.Time;
            f.Entity |= reach.Entity;
            if (reach.Above && !f.Above)
            {
                f.Above = true;
                f.AboveName = Taking(f, "parents");
                if (f.Entry)
                    f.World = Max(f.World, Access.Read);
                else if (f.World != Access.Write)
                    f.Entity = true;
            }
            foreach (var (type, use, needed, at, by) in reach.Components)
            {
                if (Same(type, f.Self.Type))
                {
                    f.Self.Use = Max(f.Self.Use, use);
                    continue;
                }
                var bound = f.Find(type);
                if (bound == null)
                {
                    bound = f.Bind(type, needed, at, by);
                    // One of the package's own physics components is named as Unity's is (PhysicsName), so that
                    // the two write the same Purr
                    bound.Name = Taking(f, Camel(PhysicsName(type)));
                }
                bound.Use = Max(bound.Use, use);
            }
            foreach (var kept in reach.Statics)
            {
                f.Statics.TryGetValue(kept.Key, out var cur);
                f.Statics[kept.Key] = Max(cur, kept.Value);
                if (!f.StaticsNames.ContainsKey(kept.Key))
                    f.StaticsNames[kept.Key] = Taking(f, Camel(RecordOf(kept.Key).Name));
            }
            foreach (var q in reach.Queries)
            {
                if (f.Queries.Any(mine => SameQuery(mine, q)))
                    continue;
                var added = new FoundQuery
                {
                    Type = q.Type, Tag = q.Tag, Inactive = q.Inactive, Named = q.Named, Read = q.Read, Changed = q.Changed,
                    Name = Taking(f, q.Name ?? ("every" + (q.Type?.Name ?? "Row"))),
                    Binding = q.Binding ?? Camel(q.Type?.Name ?? "row"),
                };
                f.Queries.Add(added);
            }
            extended.Add(saved);
            return saved;
        }

        static string Taking(Facts f, string wanted)
        {
            string name = wanted;
            for (int n = 2; IsLanguages(name) || f.Taken.Contains(name); n++)
                name = wanted + n;
            f.Taken.Add(name);
            return name;
        }

        void Restore(Saved saved)
        {
            if (saved == null || !extended.Remove(saved))
                return;
            var f = saved.F;
            f.Transform = saved.Transform;
            f.World = saved.World;
            f.Physics = saved.Physics;
            f.Physics2D = saved.Physics2D;
            f.PhysicsName = saved.PhysicsName;
            f.Physics2DName = saved.Physics2DName;
            f.GodotBody3D = saved.GodotBody3D;
            f.GodotBody2D = saved.GodotBody2D;
            f.GodotChar3D = saved.GodotChar3D;
            f.GodotChar2D = saved.GodotChar2D;
            f.GodotLayers = saved.GodotLayers;
            f.GodotVehicle = saved.GodotVehicle;
            f.Self.Use = saved.Self;
            f.Time = saved.Time;
            f.Entity = saved.Entity;
            f.Above = saved.Above;
            f.AboveName = saved.AboveName;
            f.Components.RemoveRange(saved.Components, f.Components.Count - saved.Components);
            for (int i = 0; i < saved.Components; i++)
            {
                f.Components[i].Use = saved.Uses[i];
                f.Components[i].Needed = saved.Needed[i];
            }
            f.Queries.RemoveRange(saved.Queries, f.Queries.Count - saved.Queries);
            f.Statics.Clear();
            foreach (var kv in saved.Statics) f.Statics[kv.Key] = kv.Value;
            f.StaticsNames.Clear();
            foreach (var kv in saved.StaticsNames) f.StaticsNames[kv.Key] = kv.Value;
            f.Taken = saved.Taken;
        }

        // Takes back what every view added: before the next body, and once the lowering is done.
        void Unview()
        {
            for (int i = extended.Count - 1; i >= 0; i--)
                Restore(extended[i]);
        }

        // Begin's: the body about to be lowered, in the view it's lowered in (its own class's where none is said).
        void Viewed(Facts f)
        {
            if (f != null && f.Identity != null && AnyOpen)
                Extend(f, view ?? f.Identity);
        }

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
            if (syntax == null)
                return true;
            model = ModelOf(syntax.SyntaxTree);
            view = at;
            viewed = method;
            viewedName = body ? BodyName(method, at) : ViewNameFor(method, at);
            if (body)
                BaseBody(syntax, method);
            else
                Function(syntax, method);
            Unview();
            view = null;
            viewed = null;
            viewedName = null;
            return true;
        }

        // The function a method Purr runs is compiled as where an override calls it with `base.`
        static string BodyName(IMethodSymbol method, INamedTypeSymbol at) => ViewNameFor(method, at) + "_base";

        // A method Purr runs as a function of one entity, for `base.M()` in an override: handed what the method is,
        // with its parameters as written.
        void BaseBody(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            Begin(syntax, "function");
            var f = code;
            if (f == null)
                return;
            var taken = EntryHidden(f);
            string own = Parameters(method.Parameters, syntax);
            if (own.Length > 0)
                taken.Add(own);
            Declare(method, syntax, syntax.Identifier);
            identityNames.Add(viewedName);
            Line(0, $"// `{method.ContainingType.Name}.{method.Name}` as a function, for `base.{method.Name}(...)` in an override");
            Line(0, (IsWaiting(method) ? "async " : "") + "void " + viewedName + "(" + string.Join(", ", taken) + ")");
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

        // What a method Purr runs is handed beside its parameters, as a function's are: its Transform, its components,
        // the clock, the World, its entity and the statics it uses (`Manager.Instance`: Identity.Statics). A query
        // it goes over is refused for `base.` (InheritedCall)
        List<string> EntryHidden(Facts f)
        {
            var list = new List<string>();
            if (f.Transform != Access.None)
                list.Add((f.Transform == Access.Write ? "mut " : "") + "Transform " + f.TransformName);
            if (f.Self != null && f.Self.Use != Access.None)
                list.Add((f.Self.Use == Access.Write ? "mut " : "") + ComponentName(f.Self.Type) + " " + f.Self.Name);
            foreach (var component in f.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                list.Add((component.Use == Access.Write ? "mut " : "") + ComponentName(component.Type) + " " + component.Name);
            if (f.Time && f.TimeParameter == null)
                list.Add("Time " + f.TimeName);
            if (f.World != Access.None && f.WorldParameter == null)
                list.Add((f.World == Access.Write ? "mut " : "") + "World " + f.WorldName);
            if (f.Entity)
                list.Add("Entity " + f.EntityName);
            list.AddRange(StaticsParameters(f));
            return list;
        }

        // ...and what a call passes for them.
        List<string> EntryHiddenArguments(Facts callee)
        {
            var list = new List<string>();
            if (callee.Transform != Access.None)
                list.Add(code.TransformName);
            if (callee.Self != null && callee.Self.Use != Access.None)
                list.Add(code.Find(callee.Self.Type)?.Name ?? "default");
            foreach (var component in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                list.Add(code.Find(component.Type)?.Name ?? "default");
            if (callee.Time && callee.TimeParameter == null)
                list.Add(code.TimeName);
            if (callee.World != Access.None && callee.WorldParameter == null)
                list.Add(code.WorldName);
            if (callee.Entity)
                list.Add(code.Own);
            list.AddRange(StaticsArguments(callee));
            return list;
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
            if (target.IsAbstract)
                return RefuseAt(call, "PCS0501", $"`{original.Name}` is abstract, and no class this runs for overrides it. Override it in a class that derives from `{original.ContainingType.Name}` (`{OverrideOf(original)} {{ ... }}`), or give it a body and make it `virtual`.");
            bool entry = Entries.Any(k => Has(target, k));
            if (!baseCall && entry)
                return null; // Said where calls of what Purr runs are
            var callee = Known(target);
            if (callee == null)
                return RefuseAt(call, "PCS0513", $"`{original.Name}` has no code the simulation can run.");
            if (entry && (callee.Filters.Count > 0 || callee.Candidates.Values.Any(c => c.Leading) || callee.Queries.Count > 0 || callee.Heard))
                return RefuseAt(call, "PCS0501", $"`base.{original.Name}()` can't run `{original.ContainingType.Name}.{original.Name}`, because it chooses which entities it runs for, or loops over FindAll. Move its code into a method that both `{original.Name}`s call.");
            var v = ViewOf(target, at);
            bool home = Same(v, target.ContainingType);
            string name = entry ? BodyName(target, v) : home ? PurrName(target) : ViewNameFor(target, v);
            if (entry || !home)
                Want(target, v, entry);
            else
                Reach(target);
            // Bound on the component of the class the body is of: the code's own, or one above or (an override found
            // for a region) under it
            string on = code.Find(target.ContainingType)?.Name ?? (Same(target.ContainingType, code.Self?.Type) ? code.Self.Name : null);
            var saved = Extend(callee, v);
            try
            {
                var passed = entry ? EntryHiddenArguments(callee) : HiddenArguments(callee, on, call);
                passed.AddRange(CallArguments(call, target));
                var of = SpaceOf(target);
                return (of.Length == 0 || of == space ? name : of + "." + name) + "(" + string.Join(", ", passed) + ")";
            }
            finally
            {
                Restore(saved);
            }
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
            public bool Time, Writes;
            public Access Physics, Physics2D;
            public readonly Dictionary<INamedTypeSymbol, Access> Statics = new Dictionary<INamedTypeSymbol, Access>(SymbolEqualityComparer.Default);
            public readonly List<FoundQuery> Queries = new List<FoundQuery>();
            public string MovesBy;              // The first case's class whose body moves its transform (Identity.Entities)
            public string Refused;
            public SyntaxNode At;
        }

        readonly Dictionary<string, Dispatcher> dispatchers = new Dictionary<string, Dispatcher>(StringComparer.Ordinal);

        // Whether a call of `original` through a reference to an `over` goes through such a function: it may run
        // more than one body, or the body it runs is another class's, or reaches components of classes above its own.
        bool Dispatches(IMethodSymbol original, INamedTypeSymbol over)
        {
            if (!Inherits || over == null || original.IsStatic || !IsIdentity(original.ContainingType))
                return false;
            if (IsOpen(original, over))
                return true;
            var target = Resolve(over, original);
            if (!Same(target.ContainingType, over) || !Same(target, original.OriginalDefinition))
                return true;
            return facts.TryGetValue(target, out var callee) && callee.Self != null
                && (callee.Components.Any(b => b.Parameter == null && b.Use != Access.None && IsAbove(b.Type, callee.Self.Type)) || Cuts(callee, over, new List<INamedTypeSymbol>()).Count > 0);
        }

        Dispatcher DispatcherOf(IMethodSymbol original, INamedTypeSymbol over, SyntaxNode at)
        {
            original = original.OriginalDefinition;
            string key = original.ToDisplayString() + " through " + over.ToDisplayString();
            if (dispatchers.TryGetValue(key, out var made))
                return made;
            var d = new Dispatcher { Method = original, Over = over, At = at, Name = over.Name + "_" + NameSaid(original) + "_any" };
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
                cases.Add(new Case { Root = root, Target = target, View = v, Name = Same(v, target.ContainingType) ? PurrName(target) : ViewNameFor(target, v) });
            }
            return cases;
        }

        // What a dispatcher's cases are handed (the clock, the World to change), whether one reaches more of its entity
        // than can be handed through the World, and the bodies it runs, which are the simulation's. Queued to be written.
        void Settle(Dispatcher d)
        {
            foreach (var c in d.Cases)
            {
                var callee = Known(c.Target);
                if (callee == null)
                    continue;
                var saved = Extend(callee, c.View);
                try
                {
                    d.Time |= callee.Time && callee.TimeParameter == null;
                    if (callee.PhysicsParameter == null)
                        d.Physics = Max(d.Physics, callee.Physics);
                    if (callee.Physics2DParameter == null)
                        d.Physics2D = Max(d.Physics2D, callee.Physics2D);
                    if (callee.Self != null && callee.Self.Use == Access.Write || callee.Components.Any(b => b.Use == Access.Write)
                        || callee.World == Access.Write && callee.WorldParameter == null || callee.Transform == Access.Write
                        || GodotWrites(callee))
                        d.Writes = true;
                    foreach (var kept in callee.Statics)
                    {
                        d.Statics.TryGetValue(kept.Key, out var cur);
                        d.Statics[kept.Key] = Max(cur, kept.Value);
                    }
                    if (!callee.Entry && !WaitsFirst(callee.Method))
                    {
                        foreach (var q in callee.Queries)
                            if (!d.Queries.Any(e => SameQuery(e, q)))
                                d.Queries.Add(new FoundQuery { Type = q.Type, Tag = q.Tag, Inactive = q.Inactive, Named = q.Named, Read = q.Read, Changed = q.Changed, Binding = q.Binding });
                    }
                    if (callee.Transform == Access.Write)
                        d.MovesBy ??= c.Target.ContainingType.Name;
                    // The components of the case's classes, its root's and those above it, are handed through the World,
                    // and so are its Transform and its other components (Identity.Entities, Beyond)
                }
                finally
                {
                    Restore(saved);
                }
                if (Same(c.View, c.Target.ContainingType))
                    Reach(c.Target);
                else
                    Want(c.Target, c.View, false);
                d.Refused ??= HandedRefused(d, c);
            }
            if (d.Refused == null)
                dispatchQueue.Enqueue(d);
        }

        // ThroughCall's: the call, where it goes through such a function. Null where it doesn't.
        // A coroutine, or a method that starts one, called for another entity through such a function (`target.Hurt(2)`
        // with `Hurt` overridden under `Unit`, or a body of a class above another's): the function's own Edits would
        // start the task, which isn't built yet. Ahead of the start in an Edit of the statement's (Identity.Clock,
        // `TaskThroughRefused`), whose words are for a call that is no such pick.
        string PickedTaskRefused(SyntaxNode call, IMethodSymbol original, Held held, ExpressionSyntax receiver, string name)
        {
            if (held == null || held.Kind != Hold.Reference || held.Previous || held.Transform || !Dispatches(original, held.Type))
                return null;
            var slot = Slot(original.OriginalDefinition);
            var over = Overriders(original, held.Type);
            var resolved = Resolve(held.Type, original);
            var starter = over.Select(c => Declared(c, slot)).Prepend(resolved).FirstOrDefault(m => m != null && (IsEnumerator(m.ReturnType) || StartsTasks(m)));
            if (starter == null)
                return null;
            string what = IsEnumerator(original.ReturnType) ? "is a coroutine" : $"starts a coroutine (in `{starter.ContainingType.Name}.{name}`)";
            return RefuseAt(call, "PCS0508", $"`{name}` {what}, which can't be started for `{receiver}`, because its class picks which `{name}` runs. Send it an event (`{receiver}.{EntityWord}.Send(new ...)`), and call `{name}` from an [On<T>] method of `{held.Type.Name}`.");
        }

        string DispatchCall(SyntaxNode call, IMethodSymbol original, Held held, ExpressionSyntax receiver, Func<IEnumerable<string>> arguments)
        {
            if (held == null || (held.Kind != Hold.Reference && held.Kind != Hold.Found) || held.Transform || !Dispatches(original, held.Type))
                return null;
            if (held.Previous)
                return RefuseAt(call, "PCS0528", $"`{receiver}` is the entity as the tick started, where `{original.Name}` can't be called, because it's overridden. Call it on the current entity: `{(receiver is InvocationExpressionSyntax prev && prev.Expression is MemberAccessExpressionSyntax now ? now.Expression.ToString() : "target")}.{original.Name}(...)`.");
            var d = DispatcherOf(original, held.Type, call);
            if (d.Refused != null)
                return RefuseAt(call, "PCS0522", d.Refused);
            MovedThrough(call, d, original.Name, receiver, true);
            string selfEntity = held.Kind == Hold.Reference
                ? SaidToBe(held.Entity, held.Type, EntityOf(held, call))
                : "Entity<" + ComponentName(held.Type) + ">(" + EntityOf(held, call) + ")";
            var passed = new List<string> { selfEntity };
            if (d.Time)
                passed.Add(code.TimeName);
            if (d.Physics != Access.None)
                passed.Add(code.PhysicsName);
            if (d.Physics2D != Access.None)
                passed.Add(code.Physics2DName);
            passed.Add(code.WorldName);
            foreach (var owner in d.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                passed.Add(code.StaticsNames.TryGetValue(owner, out var sname) ? sname : "default");
            foreach (var q in d.Queries)
                passed.Add(code.Queries.FirstOrDefault(mine => SameQuery(mine, q))?.Name ?? "default");
            passed.AddRange(arguments());
            var of = SpaceOf(original);
            return (of.Length == 0 || of == space ? d.Name : of + "." + d.Name) + "(" + string.Join(", ", passed) + ")";
        }

        // An identity a dispatcher is handed, as it hands it to a case's body: as it is, or that entity's component where
        // the dispatcher is handed the entity (a method of an interface's) and the body reads the component's fields.
        string HandedOn(IParameterSymbol p, IMethodSymbol target)
        {
            if (!IsIdentity(p.Type) || p.Ordinal >= target.Parameters.Length)
                return p.Name;
            var theirs = target.Parameters[p.Ordinal];
            if (!IsReferenceParameter(p) || IsReferenceParameter(theirs))
                return p.Name;
            // A body that reads nothing of it is handed nothing that costs a lookup
            return Known(target) is Facts callee && callee.Aliases.TryGetValue(theirs, out var bound) && bound.Use != Access.None
                ? "world.Get<" + ComponentName(theirs.Type) + ">(" + p.Name + ")"
                : "default";
        }

        // Where a case's body takes an identity otherwise than the dispatcher can hand it on.
        string HandedRefused(Dispatcher d, Case c)
        {
            foreach (var p in d.Method.Parameters.Where(p => IsIdentity(p.Type) && p.Ordinal < c.Target.Parameters.Length))
            {
                var theirs = c.Target.Parameters[p.Ordinal];
                bool reference = IsReferenceParameter(p), kept = IsReferenceParameter(theirs);
                string body = $"`{c.Target.ContainingType.Name}.{c.Target.Name}`";
                if (reference && !kept && Known(c.Target) is Facts callee && callee.Aliases.TryGetValue(theirs, out var bound) && bound.Use == Access.Write)
                    return $"{body} changes the fields of `{theirs.Name}`, which it can't do when it's called through `{d.Over.Name}`. Change them in a method of `{p.Type.Name}` (`{theirs.Name}.Hit(...)`), or send it an event.";
                if (!reference && kept)
                    return $"{body} stores, compares or passes on `{theirs.Name}`, but `{d.Method.ContainingType.Name}.{d.Method.Name}` only reads its fields, so a call through `{d.Over.Name}` can't run both. Use `{theirs.Name}` the same way in both, or pass the value {body} needs instead.";
            }
            return null;
        }

        // `Unit_TakeDamage_any(Entity<Unit> self, ..., mut World world, ...)`: a test for each region the entity may be
        // in, deepest first, and in each the body that runs there, handed the entity's components through Edits.
        void WriteDispatcher(Dispatcher d)
        {
            var original = d.Method;
            SyntaxNode syntax = original.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault();
            // A `get` that is a function (Identity.Properties): its property's code
            if (syntax == null && original.MethodKind == MethodKind.PropertyGet && original.AssociatedSymbol is IPropertySymbol got)
                syntax = GetterOf(got);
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
            string returns = original.ReturnsVoid ? "void" : TypeOf(original, original.ReturnType, syntax);
            var head = new List<string> { SelfOf(d.Over) + " self" };
            var takenHead = new HashSet<string>(original.Parameters.Select(p => p.Name).Concat(new[] { "self", "time", "world" }), StringComparer.Ordinal);
            if (d.Time)
                head.Add("Time time");
            string physName = null, phys2DName = null;
            if (d.Physics != Access.None)
            {
                physName = "physics";
                for (int n = 2; takenHead.Contains(physName); n++) physName = "physics" + n;
                takenHead.Add(physName);
                head.Add((d.Physics == Access.Write ? "mut " : "") + "Box3D.Physics " + physName);
            }
            if (d.Physics2D != Access.None)
            {
                phys2DName = "physics2D";
                for (int n = 2; takenHead.Contains(phys2DName); n++) phys2DName = "physics2D" + n;
                takenHead.Add(phys2DName);
                head.Add((d.Physics2D == Access.Write ? "mut " : "") + "Box2D.Physics " + phys2DName);
            }
            head.Add((d.Writes ? "mut " : "") + "World world");
            var staticsParamNames = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
            foreach (var owner in d.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
            {
                string sn = Camel(RecordOf(owner).Name);
                for (int n = 2; takenHead.Contains(sn) || IsLanguages(sn); n++) sn = Camel(RecordOf(owner).Name) + n;
                takenHead.Add(sn);
                staticsParamNames[owner] = sn;
                head.Add((d.Statics[owner] == Access.Write ? "mut " : "") + StaticsType(owner) + " " + sn);
            }
            var queryParamNames = new List<(FoundQuery Query, string Name)>();
            foreach (var q in d.Queries)
            {
                string qn = "every" + (q.Type?.Name ?? "Row");
                for (int n = 2; takenHead.Contains(qn) || IsLanguages(qn); n++) qn = "every" + (q.Type?.Name ?? "Row") + n;
                takenHead.Add(qn);
                var dq = new FoundQuery
                {
                    Type = q.Type, Tag = q.Tag, Inactive = q.Inactive, Named = q.Named, Read = q.Read, Changed = q.Changed,
                    Name = qn, Binding = q.Binding ?? Camel(q.Type?.Name ?? "row"),
                };
                queryParamNames.Add((dq, qn));
                head.Add(QueryParameter(dq));
            }
            var ownParams = new List<string>();
            foreach (var p in original.Parameters)
            {
                string paramText = Parameters(new[] { p }, syntax);
                if (!paramText.StartsWith("mut ", StringComparison.Ordinal) && IsIdentity(p.Type) && !IsReferenceParameter(p))
                {
                    bool anyWrites = d.Cases.Any(c =>
                        p.Ordinal < c.Target.Parameters.Length
                        && Known(c.Target) is Facts cf
                        && cf.Aliases.TryGetValue(c.Target.Parameters[p.Ordinal], out var b)
                        && b.Use == Access.Write);
                    if (anyWrites)
                        paramText = "mut " + paramText;
                }
                if (paramText.Length > 0)
                    ownParams.Add(paramText);
            }
            if (ownParams.Count > 0)
                head.Add(string.Join(", ", ownParams));
            Line(0, $"// `{d.Over.Name}.{NameSaid(original)}` called through a reference: the body that runs for the entity's class");
            Line(0, returns + " " + d.Name + "(" + string.Join(", ", head) + ")");
            Line(0, "{");
            for (int i = 0; i < d.Cases.Count; i++)
            {
                var c = d.Cases[i];
                bool last = i == d.Cases.Count - 1;
                int depth = 1;
                if (!last)
                {
                    Line(1, "if (world.Has<" + ComponentName(c.Root) + ">(self))");
                    Line(1, "{");
                    depth = 2;
                }
                var callee = Known(c.Target);
                var saved = Extend(callee, c.View);
                try
                {
                    var edits = new List<string>();
                    var passed = new List<string>();
                    var taken = new HashSet<string>(takenHead, StringComparer.Ordinal);
                    // The entity, said to be of the case's class: what is asked of it beside the classes' components
                    // (its Transform, another component) is then of that class's entities alone, which purrc keeps
                    string typed = Same(c.Root, d.Over) ? "self" : "Entity<" + ComponentName(c.Root) + ">(self)";
                    string handed(INamedTypeSymbol type, Access use)
                    {
                        string name = Camel(PhysicsName(type));
                        for (int n = 2; taken.Contains(name) || IsLanguages(name); n++)
                            name = Camel(PhysicsName(type)) + n;
                        taken.Add(name);
                        string entity = Same(type, d.Over) ? "self" : IsIdentity(type) ? "Entity<" + ComponentName(type) + ">(self)" : typed;
                        if (use == Access.Write)
                        {
                            edits.Add("world.Edit<" + ComponentName(type) + ">(" + entity + ", " + name + ")");
                            return name;
                        }
                        return "world.Get<" + ComponentName(type) + ">(" + entity + ")";
                    }
                    string handedRaw(string rawComp, string baseName, Access use)
                    {
                        string name = baseName;
                        for (int n = 2; taken.Contains(name) || IsLanguages(name); n++)
                            name = baseName + n;
                        taken.Add(name);
                        if (use == Access.Write)
                        {
                            edits.Add("world.Edit<" + rawComp + ">(" + typed + ", " + name + ")");
                            return name;
                        }
                        return "world.Get<" + rawComp + ">(" + typed + ")";
                    }
                    // Its Transform first, then Godot body/char/layers, as HiddenParameters lists them
                    if (callee.Transform != Access.None)
                        passed.Add(TransformHanded(callee.Transform, typed, edits, taken));
                    if (IsGodotHost)
                        GodotEachBinding(callee, (raw, label, use) => passed.Add(handedRaw(raw, label, use)));
                    if (callee.Self != null && callee.Self.Use != Access.None)
                        passed.Add(handed(callee.Self.Type, callee.Self.Use));
                    foreach (var component in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                        passed.Add(handed(component.Type, component.Use));
                    if (callee.Time && callee.TimeParameter == null)
                        passed.Add("time");
                    if (PhysicsHanded(callee) && physName != null)
                        passed.Add(physName);
                    if (Physics2DHanded(callee) && phys2DName != null)
                        passed.Add(phys2DName);
                    if (callee.World != Access.None && callee.WorldParameter == null)
                        passed.Add("world");
                    if (callee.Entity)
                        passed.Add(typed);
                    if (callee.AboveHanded)
                        passed.Add("world.ParentToWorld(self)");
                    foreach (var owner in callee.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                        passed.Add(staticsParamNames.TryGetValue(owner, out var sn) ? sn : "default");
                    if (!callee.Entry && !WaitsFirst(callee.Method))
                    {
                        foreach (var q in callee.Queries)
                            passed.Add(queryParamNames.FirstOrDefault(e => SameQuery(e.Query, q)).Name ?? "default");
                    }
                    passed.AddRange(original.Parameters.Select(p => HandedOn(p, c.Target)));
                    var of = SpaceOf(c.Target);
                    string call = (of.Length == 0 || of == space ? c.Name : of + "." + c.Name) + "(" + string.Join(", ", passed) + ")";
                    string statement = original.ReturnsVoid ? call + ";" + (last ? "" : " return;") : "return " + call + ";";
                    if (edits.Count > 0)
                    {
                        Line(depth, string.Join(", ", edits));
                        Line(depth, "{");
                        Line(depth + 1, original.ReturnsVoid ? call + ";" : "return " + call + ";");
                        Line(depth, "}");
                        if (original.ReturnsVoid && !last)
                            Line(depth, "return;");
                        // An entity with none of the components the Edit asks for, which C# would have been no object for
                        if (!original.ReturnsVoid && last)
                            Line(depth, "return default;");
                    }
                    else
                    {
                        Line(depth, statement);
                    }
                }
                finally
                {
                    Restore(saved);
                }
                if (!last)
                    Line(1, "}");
            }
            if (d.Cases.Count == 0)
                Line(1, original.ReturnsVoid ? "return;" : "return default;");
            else if (!original.ReturnsVoid && d.Cases.Count > 0)
            {
                // Every path returns where the last case's Edit does; one with no Edit returns itself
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
            return tested != null && IsIdentity(tested) && HeldOf(e, f) is Held held && held.Kind != Hold.Own && held.Kind != Hold.Lookup;
        }

        string ClassTest(SyntaxNode at, ExpressionSyntax e, INamedTypeSymbol tested, ILocalSymbol named, bool negated)
        {
            if (tested == null || !IsIdentity(tested) || !(model.GetTypeInfo(e).Type is INamedTypeSymbol over) || !IsIdentity(over) || !(HeldOf(e, code) is Held held))
                return null;
            if (held.Kind == Hold.Own || held.Kind == Hold.Lookup)
                return OwnClassTest(at, tested);
            // The name stands for what was tested wherever it's used: something worked out would be worked out again
            if (named != null && Strip(e).DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().Any(c => ApiOf(model.GetSymbolInfo(c).Symbol as IMethodSymbol) != Api.GetComponent && ApiOf(model.GetSymbolInfo(c).Symbol as IMethodSymbol) != Api.Previous))
                return RefuseAt(at, "PCS0534", $"Keep `{e}` in a local before testing it: `var other = {e};`, then `other is {tested.Name} {named.Name}`.");
            string entity = EntityOf(held, e);
            if (named != null)
                borrows[named] = SaidToBe(e, tested, entity);
            // A class at or above the reference's own is had by every entity it names: whether there is one
            if (Same(tested, over) || IsAbove(tested, over))
                return IsThere(e, !negated);
            var asked = new Held { Kind = Hold.Reference, Type = tested, Variable = held.Variable, Entity = held.Entity, Previous = held.Previous };
            if (!held.Previous)
                ReadsWhatItChanges(at, asked, true);
            string has = TheWorld(at) + (held.Previous ? ".HasPrevious<" : ".Has<") + ComponentName(tested) + ">(" + entity + ")";
            return negated ? "!" + has : has;
        }

        // ---- Properties a class under overrides ----
        //
        // Each override is its own class's component property (Identity.Properties): one that reads that class's
        // fields alone. A read of the property on the code's own entity is the one of the class the code is compiled
        // for (a region's, a view's), which the regions are cut by as by a call; one through a reference whose class
        // has overrides under it goes through a function that tests the entity.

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
            if (!PropertiesOverridden || f.Syntax == null || f.Identity == null)
                return list;
            foreach (var name in f.Syntax.Under<SimpleNameSyntax>())
            {
                if (!(f.Model.GetSymbolInfo(name).Symbol is IPropertySymbol property) || !OverridableProperty(property))
                    continue;
                var receiver = name.Parent is MemberAccessExpressionSyntax m && m.Name == name ? m.Expression : null;
                if (receiver != null && (receiver is BaseExpressionSyntax || !(HeldOf(receiver, f) is Held held) || held.Kind != Hold.Own && held.Kind != Hold.Lookup))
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
        // property that a class under it overrides. Null where it doesn't. `reaching` where it is a field above alone,
        // which a method is handed (the entity has that component too): a `get` alone with it is a function.
        string AboveRead(IPropertySymbol property, PropertyDeclarationSyntax syntax, CachedModel m, out bool reaching)
        {
            reaching = false;
            if (!Inherits)
                return null;
            string above = null;
            foreach (var (body, _) in AccessorsOf(syntax))
                foreach (var name in body.DescendantNodesAndSelf().OfType<SimpleNameSyntax>())
                {
                    var symbol = m.GetSymbolInfo(name).Symbol;
                    if (!(symbol is IFieldSymbol || symbol is IPropertySymbol) || symbol.IsStatic || !IsIdentity(symbol.ContainingType))
                        continue;
                    if (IsAbove(symbol.ContainingType, property.ContainingType))
                        above ??= $"reads `{symbol.Name}`, {(symbol is IPropertySymbol ? "a property" : "a field")} of the base class `{symbol.ContainingType.Name}`";
                    else if (OverridableProperty(symbol) && HasSubclasses(property.ContainingType))
                        return $"reads `{symbol.Name}`, which a class derived from `{property.ContainingType.Name}` can override";
                }
            reaching = above != null;
            return above;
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

        // A read of such a property, as Identity.Code names it: on the code's own entity, the property of the class
        // it's compiled for; through a reference or a row, of the class the entity is. Null where it is none.
        string InheritedProperty(SyntaxNode at, ISymbol symbol, ExpressionSyntax receiver, Held held)
        {
            if (!PropertiesOverridden || code == null || !OverridableProperty(symbol) || IsChanged((ExpressionSyntax)at))
                return null;
            var property = (IPropertySymbol)symbol;
            if (receiver is BaseExpressionSyntax)
                return null; // `base.P`: the property it names
            if (held == null || held.Kind == Hold.Own || held.Kind == Hold.Lookup)
            {
                var read = ResolveProperty(view ?? code.Identity, property);
                if (read.IsAbstract)
                    return RefuseAt(at, "PCS0501", $"`{property.Name}` is abstract, and no class this runs for overrides it. Override it in a class that derives from `{read.ContainingType.Name}` (`{OverrideOf(property)} => ...;`), or give it code and make it `virtual`.");
                return IdentityField(at, read, OwnerName(read.ContainingType));
            }
            if (held.Transform || held.Kind == Hold.Edited || !(at is MemberAccessExpressionSyntax m))
                return null;
            var over = held.Type;
            var getter = property.GetMethod.OriginalDefinition;
            if (!IsOpen(getter, over))
            {
                var read = ResolveProperty(over, property);
                return read.IsAbstract ? null : HeldField(m, read, Rebase(held, read.ContainingType, code) ?? NotOnRow(m, held, read.ContainingType));
            }
            var d = PropertyDispatcherOf(property, over, held.Previous);
            string entity = SaidToBe(held.Kind == Hold.Reference ? held.Entity : m.Expression, over, EntityOf(held, m.Expression));
            var of = SpaceOf(property);
            return (of.Length == 0 || of == space ? d.Name : of + "." + d.Name) + "(" + entity + ", " + TheWorld(at) + ")";
        }

        // Facts': a read of such a property through a row of a FindAll asks the World which class the entity is.
        bool OpenPropertyRead(MemberAccessExpressionSyntax access, Facts f)
        {
            if (!PropertiesOverridden || !(ModelFor(f).GetSymbolInfo(access).Symbol is IPropertySymbol property) || !OverridableProperty(property))
                return false;
            return HeldOf(access.Expression, f) is Held held && held.Kind != Hold.Own && held.Kind != Hold.Lookup && held.Type != null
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
            var d = new PropertyDispatcher { Property = property, Over = over, Previous = previous, Name = over.Name + "_" + property.Name + (previous ? "_previous" : "") + "_any" };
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

        // `int Unit_MaxHealth_any(Entity<Unit> self, World world)`: the property of the entity's class, deepest first.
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
            Line(0, $"// `{d.Over.Name}.{d.Property.Name}` read through a reference{(d.Previous ? ", as the tick started" : "")}: the property of the entity's class");
            Line(0, TypeOf(d.Property, d.Property.Type, syntax) + " " + d.Name + "(" + SelfOf(d.Over) + " self, World world)");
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
