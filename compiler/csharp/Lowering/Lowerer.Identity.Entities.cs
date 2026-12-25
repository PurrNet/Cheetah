// What an identity's code does with other entities, beside reading and changing a reference's fields
// (Identity.References): the methods and commands it calls on a reference, the other components and the Transform
// it reaches from one (`target.GetComponent<Body>()`, `target.transform.localPosition`), `target?.`, the loops over
// FindAll<T>(), and the entities it makes: what the lines after a Spawn or an Instantiate set of the new entity is
// set where it is made (a prefab as a value is Identity.Prefabs).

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
        // ---- Calls ----

        // An identity handed to a method that reads and writes its fields: the component, as the code holds it.
        string ComponentArgument(ExpressionSyntax e, IParameterSymbol parameter)
        {
            var held = HeldOf(e, code);
            if (held == null)
                return IsNull(e)
                    ? RefuseAt(e, "PCS0528", $"`{parameter.ContainingSymbol.Name}` needs a `{parameter.Type.Name}`, and this passes null. Test first: `if (x != null) {parameter.ContainingSymbol.Name}(x);`")
                    : Expression(e);
            // The code's own, of a class under the one asked: the entity's component of that class (Identity.Inherit)
            if (held.Kind != Hold.Reference)
                return ComponentText(parameter.Type is INamedTypeSymbol asked ? Rebase(held, asked, code) ?? held : held, e);
            var edit = EditingOf(held);
            if (edit != null)
            {
                editNames++;
                return edit.Name;
            }
            bool writes = Known(parameter.ContainingSymbol as IMethodSymbol) is Facts callee && callee.Aliases.TryGetValue(parameter, out var handed) && handed.Use == Access.Write;
            if (writes)
                return RefuseAt(e, "PCS0528", held.Previous
                    ? $"`{parameter.ContainingSymbol.Name}` changes its `{parameter.Type.Name}`, and `{e}` is the entity as the tick started, which can't change. Pass the current entity."
                    : $"`{parameter.ContainingSymbol.Name}` changes another entity's `{parameter.Type.Name}`, so call it on its own line, then read the result.");
            return ReferenceComponent(held, e);
        }

        // AddComponent: the component added to its entity. An identity whose code reaches `transform` runs only for
        // entities that have a Transform, and Unity's objects always have one: an entity that may have none is given
        // one with it. One that has it keeps its values (`Add` of a component an entity has would replace them), so
        // the World is asked: one statement, an `if` with its `else`, wherever the call stood.
        string Added(InvocationExpressionSyntax call, ExpressionSyntax receiver, ITypeSymbol type, string value)
        {
            if (TreeAdded(call, receiver, type) is string refused)
                return refused; // A second class of one tree (Identity.Inherit)
            if (code != null && type is INamedTypeSymbol added && IsIdentity(added)
                && (receiver == null || SelfEntity(receiver, code) ? view ?? code.Identity : HeldOf(receiver, code)?.Type) is INamedTypeSymbol has && IsIdentity(has)
                && BothImplement(call, new[] { has, added }, $"adds {An(added.Name)} to an entity that is {An(has.Name)}") is string both)
                return both; // ...and a second class an interface picks between (Identity.Interfaces)
            string entity = On(receiver);
            if (code == null || !GivesTransform(code, call, type))
                return entity + ".Add(" + value + ")";
            return "if (" + TheWorld(call) + ".Has<Transform>(" + entity + ")) " + entity + ".Add(" + value + "); else " + entity + ".Add(" + value + ", Transform)";
        }

        // The entity AddComponent and RemoveComponent are for: the code's own, or the one their receiver names.
        string On(ExpressionSyntax receiver) =>
            receiver == null || SelfEntity(receiver, code) ? OwnEntity(receiver) : EntityText(receiver);

        // Whose owner `receiver.GiveOwnership(player)` sets: the entity's, whichever of its classes names it, so that
        // `made.GetComponent<SimulatedIdentity>()`, for a prefab whose class the game doesn't know, is `made`
        string Owned(ExpressionSyntax receiver) =>
            On(receiver != null && Strip(receiver) is InvocationExpressionSyntax any && model.GetSymbolInfo(any).Symbol is IMethodSymbol got && ApiOf(got) == Api.GetComponent
                && got.TypeArguments.Length == 1 && IsIdentityBase(got.TypeArguments[0]) ? ReceiverOf(any) : receiver);

        // `out _`, `out var _`, `out Health _`
        bool GivesNothing(ArgumentSyntax given) =>
            given.Expression is DeclarationExpressionSyntax { Designation: DiscardDesignationSyntax } || model.GetSymbolInfo(given.Expression).Symbol is IDiscardSymbol;

        // GetComponent<T>(), TryGetComponent and HasComponent<T>() on another entity: asked of the World.
        string OtherComponent(InvocationExpressionSyntax call, IMethodSymbol method, Api api, ExpressionSyntax receiver, ITypeSymbol type)
        {
            if (IsSimulatedInterface(type))
                return InterfaceComponent(call, method, api, receiver, (INamedTypeSymbol)type);
            if (!IsComponentType(type))
                return NotAComponent(call, type, method.Name);
            bool previous = PreviousOf(receiver, code);
            string name = ComponentName(type), entity = EntityText(receiver), world = TheWorld(call);
            // Another object's Rigidbody: the entity, where it has a body that moves (Unity.Physics.Kept)
            if (IsMovedBody(type))
            {
                if (api == Api.TryGetComponent)
                    return TriedBody(call, type, entity, world, previous);
                string body = OtherBody(call, type, entity, previous);
                return api == Api.HasComponent ? world + (previous ? ".HasPrevious<" : ".Has<") + name + ">(" + body + ")" : body;
            }
            string has = world + (previous ? ".HasPrevious<" : ".Has<") + name + ">(" + entity + ")";
            switch (api)
            {
                case Api.HasComponent:
                    return has;
                case Api.TryGetComponent:
                {
                    var given = call.ArgumentList.Arguments.Last();
                    if (GivesNothing(given))
                        return has;
                    if (!(given.Expression is DeclarationExpressionSyntax))
                        return RefuseAt(call, "PCS0504", $"Declare the component in the call: `TryGetComponent(out {type.Name} {char.ToLowerInvariant(type.Name[0]) + type.Name.Substring(1)})`");
                    // An identity's is a reference from here on (its fields are read and changed where they are); a
                    // struct's is a copy, in C# too
                    if (IsIdentity(type) || IsPurrChunkViewer(type) || IsPurrMeshCollider(type) || IsKeptAlone(type))
                        return has;
                    return world + (previous ? ".TryGetPrevious<" : ".TryGet<") + name + ">(" + entity + ", " + Argument(given) + ")";
                }
            }
            // An identity's is the entity, said to have it (`Entity<Enemy>(x)`): through it, an entity with none is none
            return IsIdentity(type) || IsPurrChunkViewer(type) || IsPurrMeshCollider(type) || IsKeptAlone(type)
                ? SaidToBe(call, (INamedTypeSymbol)type, entity)
                : world + (previous ? ".GetPrevious<" : ".Get<") + name + ">(" + entity + ")";
        }

        // A method of an identity called for another entity (`target.Hit(2)`, a row's): it is handed that entity's
        // component, and the entity where it uses it.
        string ThroughCall(InvocationExpressionSyntax call, IMethodSymbol method, IMethodSymbol original, Facts callee, Held held, ExpressionSyntax receiver) =>
            ThroughCall(call, original, callee, held, receiver, null, () => CallArguments(call, method));

        // ...and a property's `get` that is a function, read for another entity: `given` is that entity's component,
        // as the read has it already.
        string ThroughCall(SyntaxNode call, IMethodSymbol original, Facts callee, Held held, ExpressionSyntax receiver, string given, Func<IEnumerable<string>> arguments)
        {
            string owner = original.ContainingType.Name;
            bool got = original.MethodKind == MethodKind.PropertyGet;
            string name = got ? original.AssociatedSymbol.Name : original.Name;
            // A task started for another entity is started in an Edit of it (Identity.Clock); through a call that picks
            // the entity's class, not yet (Identity.Inherit)
            if (PickedTaskRefused(call, original, held, receiver, name) is string picked)
                return picked;
            // One whose body turns on the entity's class, or is another class's (Identity.Inherit): checked before
            // `callee == null` so calls to `abstract` methods through a base reference dispatch cleanly!
            if (DispatchCall(call, original, held, receiver, arguments) is string dispatched)
                return dispatched;
            if (callee == null)
                return RefuseAt(call, "PCS0513", $"`{name}` has no code the simulation can run. Give it a body.");
            if (TaskThroughRefused(call, original, held, receiver, name, owner) is string started)
                return started;
            // What it reaches of its entity beside its own fields is that entity's: read through the World, or changed in
            // the Edit the call is in (Beyond, below)
            var beyond = BeyondOf(callee);
            // One that changes the entity inside a larger expression (`hand.Add(deck.Draw())`): made in an Edit on the
            // line before, into a local the line reads (Identity.Before)
            if (!got && call is InvocationExpressionSyntax invoked && ChangesBefore(invoked, held, callee.Self != null && callee.Self.Use == Access.Write, beyond))
                return Before(invoked, original, callee, receiver, name, beyond) ?? "default";
            if (beyond.Count > 0 && BeyondRefused(call, callee, beyond, held, receiver, name, owner, got) is string refusedBeyond)
                return refusedBeyond;
            // The devices this code is handed are its own entity's owner's (Identity.Input)
            if (callee.Devices && callee.DevicesParameter == null || callee.Screen && callee.InputParameter == null)
                return RefuseAt(call, "PCS0510", $"`{name}` {(callee.Devices ? "reads player input" : "uses the player's camera and screen")}, which is only available here for this object's owner, not `{receiver}`'s. Read it in a [Simulate] method of `{owner}`, or pass `{name}` the values.");
            if (callee.ViewTime && callee.ViewTimeParameter == null)
                return RefuseAt(call, "PCS0510", $"`{name}` uses the owning player's view time, which is only available here for this object, not `{receiver}`. Call it in a [Simulate] method of `{owner}`, or pass `ViewTime`.");
            bool writes = callee.Self != null && callee.Self.Use == Access.Write;
            // Its class's component, where the body uses it: one that reads none (`ball.Rising()` reading only its body)
            // reads nothing of it here
            bool uses = callee.Self != null && callee.Self.Use != Access.None;
            string component = null;
            if (held.Kind == Hold.Reference)
            {
                var edit = EditingOf(held);
                if (edit == null && writes)
                    return RefuseAt(call, "PCS0528", held.Previous
                        ? $"`{name}` changes its `{owner}`, and `{receiver}` is the entity as the tick started, which can't change. Call it on the current entity."
                        : $"`{name}` changes another entity's `{owner}`, so call it on its own line, `{receiver}.{name}(...);`, then read the result.");
                if (uses)
                    component = given ?? ReferenceComponent(held, call);
            }
            else
            {
                // (...but this machine's code changes its rows' [Local] fields where they are: LocalRows)
                bool changedRow = held.Kind == Hold.Found && held.Variable != null && code.Found.TryGetValue(held.Variable, out var rows) && rows.Changed;
                if (writes && !changedRow)
                    return RefuseAt(call, "PCS0522", $"`{name}` changes its `{owner}`, and a query's rows are read-only. Loop with `foreach (var found in FindAll<{owner}>())`, or use `world.Edit({receiver.ToString().Split('.')[0]}.entity, (ref {owner} changed) => {{ ... }})`.");
                if (uses)
                    component = given ?? ComponentText(held, receiver);
            }
            Reach(original);
            var passed = new List<string>();
            // ...in the order a function is handed them (HiddenParameters): its Transform, Godot body/char/layers, its own component, the others
            var handed = beyond.Count == 0 ? null : BeyondHanded(call, beyond, held, receiver, name, IsEnumerator(original.ReturnType) || StartsTasks(original));
            if (callee.Transform != Access.None)
                passed.Add(handed[""]);
            if (IsGodotHost)
                GodotEachBinding(callee, (raw, _, __) => passed.Add(handed[raw]));
            if (callee.ChunksStreaming != Access.None)
                passed.Add("chunksStreaming");
            if (uses)
                passed.Add(component);
            foreach (var other in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                passed.Add(handed[ComponentName(other.Type)]);
            if (callee.Time && callee.TimeParameter == null)
                passed.Add(code.TimeName);
            if (PhysicsHanded(callee))
                passed.Add(code.PhysicsName);
            if (Physics2DHanded(callee))
                passed.Add(code.Physics2DName);
            if (callee.World != Access.None && callee.WorldParameter == null)
                passed.Add(code.WorldName);
            if (callee.Entity)
                passed.Add(EntityOf(held, call));
            // What is above that entity, for a place in the world (Places): asked of the World for it
            if (callee.AboveHanded)
                passed.Add(TheWorld(call) + ".ParentToWorld(" + EntityOf(held, call) + ")");
            LentAtOnce(callee, call);
            passed.AddRange(SharedArguments(callee));
            passed.AddRange(arguments());
            return Reference(original) + "(" + string.Join(", ", passed) + ")";
        }

        // ---- A component a function is handed, and its entity ----

        // A function's parameter of an identity's type that it uses as the component (not as a reference,
        // IsReferenceParameter) is handed what its caller holds: the caller's own entity's component, or another
        // entity's, changed in the Edit the call is in. A method called on it runs for that component's entity, which is
        // the caller's only where the caller hands its own. So where such a method uses its entity (`Destroy(gameObject)`,
        // a shown line, a Send), through any chain of functions, each is handed that entity beside the component:
        //     world.Edit<Bag>(station.bag, bag) { Consume(bag, station.bag, 2); }
        //     void Consume(mut Bag bag, Entity bagEntity, int cost) { Bag_Remove(bag, bagEntity, cost); }
        // A static function's, a plain class's instance method's, a ScriptableObject's (beside its row, `self`), an
        // identity's own helper's. One whose calls on it use no entity is handed none.
        static bool HandedComponent(Facts f, Bound b) => b != null && f != null && !f.Entry && b.Parameter != null && b != f.Self;

        // The facts' (Reach): a method called on such a component changes its fields, and uses its entity where the
        // method uses its own. Nothing else of that entity is handed: a call that reaches more is refused (HandedRefused).
        static bool HandedReach(Bound handed, Facts callee)
        {
            bool changed = false;
            if (callee.Entity && !handed.EntityHanded)
                handed.EntityHanded = changed = true;
            if (callee.Self != null)
                changed |= Raise(ref handed.Use, callee.Self.Use);
            return changed;
        }

        // ...and a call that hands such a component of the code's to a function that needs its entity: the code is handed
        // that entity beside its own such component, or uses its own entity for its own component. A reference's entity,
        // a row's, is named where the call is.
        bool EntityPassed(Facts f, Passed argument)
        {
            var bound = argument.Bound;
            if (bound == null)
            {
                var held = HeldOf(argument.Value, f);
                if (held == null || held.Kind != Hold.Own && held.Kind != Hold.Lookup)
                    return false;
                bound = held.Bound;
            }
            if (HandedComponent(f, bound))
            {
                if (bound.EntityHanded)
                    return false;
                return bound.EntityHanded = true;
            }
            if (f.Entity)
                return false;
            return f.Entity = true;
        }

        // The parameter written beside such a component, where the function is handed its entity (Lowerer.Code, Parameters).
        string HandedParameter(IParameterSymbol p) =>
            facts.TryGetValue(((IMethodSymbol)p.ContainingSymbol).OriginalDefinition, out var learned) && learned.Aliases.TryGetValue(p, out var handed)
                && HandedComponent(learned, handed) && handed.EntityHanded && handed.EntityName != null
                ? "Entity " + handed.EntityName
                : null;

        // ...and the argument a call writes beside the component (CallArguments): the entity the argument holds it of.
        // A reference's (`station.bag`, the entity of the Edit the call is in), a row's, the code's own, or the one the
        // code is handed beside its own such component.
        string HandedArgument(ExpressionSyntax e, IParameterSymbol declared)
        {
            if (!(Known((IMethodSymbol)declared.ContainingSymbol) is Facts callee) || !callee.Aliases.TryGetValue(declared, out var handed)
                || !HandedComponent(callee, handed) || !handed.EntityHanded)
                return null;
            var held = HeldOf(e, code);
            if (held == null)
                return IsNull(e) ? "default" // (refused with the component: ComponentArgument)
                    : RefuseAt(e, "PCS0527", $"`{NameSaid(callee.Method)}` needs to know which entity `{e}` is on. Pass a field, local or parameter that holds the `{declared.Type.Name}`.");
            return EntityOf(held, e);
        }

        // The entity of such a component where the code names it (EntityOf): the one it is handed beside it.
        string HandedEntityOf(Bound handed, SyntaxNode at) =>
            handed.EntityName ?? RefuseAt(at, "PCS0527", $"`{NameSaid(code.Method)}` uses the object of `{handed.Parameter.Name}`, but only gets its `{handed.Type.Name}` component. Add `if ({handed.Parameter.Name} == null) return;` first to get the whole object.");

        // A method called on such a component that reaches more of its object than its fields and its entity: its
        // Transform, its other components, its place in the world, its owner's devices. None is handed beside the
        // component, so the call is refused, with what to write; null where it can be made.
        string HandedRefused(SyntaxNode call, IMethodSymbol original, Facts callee, Bound handed, ExpressionSyntax receiver)
        {
            if (callee == null)
                return null;
            // (Its code is the simulation's all the same, refused or not: nothing it does is plain C#)
            Reach(original);
            string name = NameSaid(original), function = NameSaid(code.Method), type = handed.Type.Name;
            string what = callee.Transform != Access.None ? "`transform`"
                : callee.Components.FirstOrDefault(b => b.Parameter == null && b.Use != Access.None) is Bound other ? $"`{other.Type.Name}`"
                : callee.AboveHanded ? "place in the world"
                : null;
            if (what != null)
                return RefuseAt(call, "PCS0522", $"`{name}` needs the object's {what}, and `{function}` only gets the `{type}` component. Add `if ({receiver} == null) return;` to `{function}` to get the whole object.");
            if (callee.Devices && callee.DevicesParameter == null || callee.Screen && callee.InputParameter == null)
                return RefuseAt(call, "PCS0510", $"`{name}` {(callee.Devices ? "reads player input" : "uses the player's camera and screen")}, which is only available here for this object's owner, not `{receiver}`'s. Read it in a [Simulate] method of `{type}`, or pass `{name}` the values.");
            if (callee.ViewTime && callee.ViewTimeParameter == null)
                return RefuseAt(call, "PCS0510", $"`{name}` uses the owning player's view time, which is only available here for this object, not `{receiver}`. Call it in a [Simulate] method of `{type}`, or pass `ViewTime`.");
            if (callee.Entity && handed.EntityName == null)
                return HandedEntityOf(handed, call);
            return null;
        }

        // ...and one of a class under another or above one (Identity.Inherit): which body runs, and which component of the
        // classes above it the call is handed, are the object's, which a function handed one component doesn't hold.
        // Null where the component's class is in no such tree, and nothing differs.
        string HandedLineageRefused(SyntaxNode call, IMethodSymbol original, Bound handed, ExpressionSyntax receiver)
        {
            if (BaseIdentity(handed.Type) == null && !HasSubclasses(handed.Type) && Same(original.ContainingType, handed.Type))
                return null;
            // (Each body it may run is the simulation's all the same: nothing they do is plain C#)
            foreach (var each in Subtree(handed.Type))
                Reach(Resolve(each, original));
            string function = NameSaid(code.Method);
            return RefuseAt(call, "PCS0522", $"`{NameSaid(original)}` depends on the object's class, and `{function}` only gets the `{handed.Type.Name}` component. Add `if ({receiver} == null) return;` to `{function}` to get the whole object.");
        }

        // ---- What a method reaches of another entity beside its own fields ----

        // `enemy.TakeDamage(10)` where `TakeDamage` reads or moves its own `transform`, or uses another component of its
        // own object (`GetComponent<Animator>()` with no test, a Rigidbody): called for another entity, each is that
        // entity's. A body that reads one is handed it as the World has it (`world.Get<Transform>(enemy.target)`, a
        // copy, as a read-only parameter is); one that changes it is handed it by an Edit of that entity, listed with
        // the Edit the call is in (`world.Edit<Health>(t, health), world.Edit<Transform>(t, healthTransform) { ... }`).
        // What a body reaches is the facts' (worked out once a method, with what it calls), not the call's; the caller
        // reaches it through its World (ReachBeyond), which is what its schedule is told.
        sealed class OwnPart
        {
            public INamedTypeSymbol Type;       // Null: the Transform (unless RawComponent is set)
            public string RawComponent;         // Non-null: Godot body/character/layers Purr component name
            public Access Use;
        }

        // What a method reaches of its own entity beyond its class's fields: its Transform, then the other components
        // it is handed (as HiddenParameters lists them). A component of a class above its own is not here: that call
        // goes through a function that tests the entity (Identity.Inherit).
        List<OwnPart> BeyondOf(Facts callee)
        {
            var list = new List<OwnPart>();
            if (callee == null)
                return list;
            if (callee.Transform != Access.None)
                list.Add(new OwnPart { Use = callee.Transform });
            if (IsGodotHost)
                GodotEachBinding(callee, (raw, _, use) => list.Add(new OwnPart { RawComponent = raw, Use = use }));
            foreach (var b in callee.Components.Where(b => b.Parameter == null && b.Use != Access.None && !(callee.Self != null && IsAbove(b.Type, callee.Self.Type))))
                list.Add(new OwnPart { Type = b.Type, Use = b.Use });
            return list;
        }

        string BeyondText(OwnPart b) => b.RawComponent ?? (b.Type == null ? "Transform" : ComponentName(b.Type));

        // The facts': a call for another entity (a reference, a row) reaches what its body reaches beyond its class's
        // fields, of that entity, through the World. Its class's entities need what the body needs (NeedsOf).
        readonly HashSet<IMethodSymbol> calledForAnother = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        bool ReachBeyond(Facts f, Held through, Facts callee)
        {
            if (through == null || through.Kind == Hold.Own || through.Kind == Hold.Lookup)
                return false;
            bool changed = calledForAnother.Add(callee.Method);
            // A body that reads its place in the world and changes nothing of its Transform is handed a copy, which
            // Purr's `position` can't place: it asks the World for its entity's (PlacedThroughWorld)
            if (PlacedThroughWorld(callee))
            {
                changed |= !callee.Entity;
                callee.Entity = true;
                changed |= Raise(ref callee.World, Access.Read);
            }
            foreach (var b in BeyondOf(callee))
            {
                if (b.RawComponent != null)
                    changed |= Raise(ref f.World, b.Use);
                else
                    changed |= Reached(f, new Held { Kind = Hold.Reference, Type = b.Type, Transform = b.Type == null, Entity = through.Entity, Variable = through.Variable, Previous = through.Previous }, b.Use);
            }
            if (callee.AboveHanded)
                changed |= Raise(ref f.World, Access.Read);
            changed |= Raise(ref f.ChunksStreaming, callee.ChunksStreaming);
            return changed;
        }

        // A method of its own a method called for another entity calls (`Die()` in `enemy.TakeDamage(10)`) runs for that
        // entity too, handed what its caller was: a copy of the entity's Transform where the caller only reads it, so it
        // reads its place in the world as the caller would (PlacedThroughWorld). One that changes it hands on its Edit's.
        bool ReachedThrough(Facts f, Facts callee)
        {
            if (callee.Entry || callee.Transform == Access.None || f.Transform != Access.Read || !calledForAnother.Contains(f.Method))
                return false;
            bool changed = calledForAnother.Add(callee.Method);
            if (PlacedThroughWorld(callee))
            {
                changed |= !callee.Entity;
                callee.Entity = true;
                changed |= Raise(ref callee.World, Access.Read);
            }
            return changed;
        }

        // A method called for another entity that reads its own place in the world and changes nothing of its Transform
        // (`Vector3.Distance(transform.position, ...)` in `enemy.Alert()`): what the call hands it is a copy of that
        // entity's Transform, as the World has it, and Purr's `position` is the place of a Transform held with its
        // entity. It reads `world.LocalToWorld(entity).c3.xyz` instead, the same bits, for every caller.
        bool PlacedThroughWorld(Facts f) =>
            f != null && f.Positioned && f.Transform == Access.Read && !f.Entry && calledForAnother.Contains(f.Method);

        // The first thing a method changes beyond its class's fields, called on `on`: what its call's Edit is of, where
        // the method changes nothing of its own class (`enemy.Knockback()` moving the enemy's transform).
        Held BeyondWritten(IMethodSymbol method, Held on)
        {
            if (on == null || on.Previous || !(on.Kind == Hold.Reference || on.Kind == Hold.Found))
                return null;
            var original = (method.ReducedFrom ?? method).OriginalDefinition;
            if (original.IsStatic || original.MethodKind != MethodKind.Ordinary || !IsIdentity(original.ContainingType) || original.DeclaringSyntaxReferences.Length == 0
                || Entries.Any(k => Has(original, k)) || Dispatches(original, on.Type) || !(Known(original) is Facts callee))
                return null;
            var first = BeyondOf(callee).FirstOrDefault(b => b.Use == Access.Write);
            if (first == null)
                return null;
            if (first.RawComponent != null)
                return new Held { Kind = Hold.Reference, Type = on.Type, Beside = true, Entity = on.Entity, Variable = on.Variable };
            return new Held { Kind = Hold.Reference, Type = first.Type, Transform = first.Type == null, Entity = on.Entity, Variable = on.Variable };
        }

        // What can't be handed, with what to write: a change of the entity as the tick started, a place in the world as
        // it started (only each entity's own values are kept), a change through a row of a query, which is read.
        string BeyondRefused(SyntaxNode call, Facts callee, List<OwnPart> beyond, Held held, ExpressionSyntax receiver, string name, string owner, bool got)
        {
            var written = beyond.FirstOrDefault(b => b.Use == Access.Write);
            string what(OwnPart b) => b.RawComponent != null ? $"its `{b.RawComponent}`" : b.Type == null ? "its `transform`" : $"its `{b.Type.Name}`";
            if (held.Previous && written != null)
                return RefuseAt(call, "PCS0528", $"`{name}` changes {what(written)}, and `{receiver}` is the entity as the tick started, which can't change. Use `{NamedBy(receiver)}.{name}(...)`.");
            if (held.Previous && (callee.AboveHanded || PlacedThroughWorld(callee)))
                return RefuseAt(call, "PCS0515", $"`{name}` reads its place in the world, and `{receiver}` only has its local place as the tick started. Use `{NamedBy(receiver)}.{name}(...)`, or read `transform.localPosition` in `{name}`.");
            if (written != null && held.Kind == Hold.Row)
                return RefuseAt(call, "PCS0522", $"`{name}` changes {what(written)}, and a query's rows are read-only. Loop with `foreach (var found in FindAll<{owner}>())`.");
            if (written != null && held.Kind == Hold.Edited)
                return RefuseAt(call, "PCS0522", $"`{name}` changes {what(written)}, which this Edit can't reach from `{receiver}`. Call `{name}` on a reference to the entity.");
            if (written != null && (got || !(EntityEditing(held) is Editing)))
                return RefuseAt(call, "PCS0528", $"`{name}` changes {what(written)} on another entity, so call it on its own line, `{receiver}.{name}(...);`, then read the result.");
            return null;
        }

        // What the call hands for each thing beyond its class's fields: by "" the Transform, and each other component
        // by its Purr name. A read is a copy as the World has it, worked out before an Edit the call is in (so the Edit
        // can still be put off); a change is a name of the Edit the call is in, added to it where it is of another
        // component of the same entity.
        Dictionary<string, string> BeyondHanded(SyntaxNode call, List<OwnPart> beyond, Held held, ExpressionSyntax receiver, string name, bool starts)
        {
            var handed = new Dictionary<string, string>(StringComparer.Ordinal);
            string entity = null;
            foreach (var b in beyond)
            {
                string key = b.RawComponent ?? (b.Type == null ? "" : ComponentName(b.Type));
                string type = BeyondText(b);
                if (b.Use == Access.Write)
                {
                    var edit = EntityEditing(held);
                    // Another entity's Transform changed keeps the method on one thread (Costs says it where the Edit
                    // is the Transform's own). A coroutine's start keeps it there already, said at the start (PCS0915),
                    // and its task takes the Transform the same whether it moves it or only reads it (`TaskForAnother`)
                    if (b.RawComponent == null && b.Type == null && !edit.Of.Transform && !starts && code != null && Threaded)
                        ReportThread(call, "PCS0903", MovedWords(name, receiver));
                    handed[key] = EditedBeside(edit, b, held);
                    continue;
                }
                entity ??= EntityOf(held, call);
                string read = TheWorld(call) + (held.Previous ? ".GetPrevious<" : ".Get<") + type + ">(" + entity + ")";
                string last = LastName(held.Variable == null ? held.Entity : NamedBy(receiver)) ?? "other";
                string suffix = b.RawComponent != null ? b.RawComponent.Replace(".", "") : b.Type == null ? "Transform" : Capitalize(b.Type.Name);
                handed[key] = receiver == null ? read : Hoisted(read, receiver, last + suffix);
            }
            ReadsBeyond(call, beyond, held, receiver, name);
            return handed;
        }

        // The Edit being written of the entity a reference names, of whichever of its components: the one a call that
        // changes more of that entity than one component is in.
        Editing EntityEditing(Held held)
        {
            if (held == null || held.Previous || editing.Count == 0)
                return null;
            string path = EntityPath(held);
            for (int i = editing.Count - 1; i >= 0; i--)
            {
                var edit = editing[i];
                if (edit.Of.Previous)
                    continue;
                if (path != null ? EntityPath(edit.Of) == path : edit.Of.Entity == held.Entity && Same(edit.Of.Variable, held.Variable))
                    return edit;
            }
            return null;
        }

        // KeyOf without the component: what says two references name one entity.
        string EntityPath(Held held) =>
            held.Variable != null ? held.Variable.Name + "@" + (held.Variable.Locations.FirstOrDefault()?.SourceSpan.Start ?? 0) : Path(held.Entity);

        // The name a component of the entity an Edit is of has in its block: the Edit's own, where it is of that
        // component, else an Edit listed with it (`, world.Edit<Transform>(t, healthTransform)`), made once a block.
        string EditedBeside(Editing edit, OwnPart b, Held held)
        {
            if (b.RawComponent == null && (b.Type == null ? edit.Of.Transform : !edit.Of.Transform && Same(edit.Of.Type, b.Type)))
            {
                editNames++;
                return edit.Name;
            }
            string type = BeyondText(b);
            var listed = edit.Beside.FirstOrDefault(x => x.Key == type);
            if (listed.Key != null)
                return listed.Value;
            string named;
            if (b.RawComponent != null)
                named = Fresh((edit.Name ?? "other") + b.RawComponent.Replace(".", ""));
            else
            {
                var of = new Held { Kind = Hold.Reference, Type = b.Type, Transform = b.Type == null, Entity = edit.Of.Entity, Variable = edit.Of.Variable };
                named = EditName(of);
                // Named for the entity's own component where the Edit's name is the reference's (`target`, `targetTransform`)
                if (b.Type == null && named == "otherTransform" && edit.Name != null)
                    named = Fresh(edit.Name + "Transform");
            }
            code.Taken.Add(named);
            edit.Beside.Add(new KeyValuePair<string, string>(type, named));
            return named;
        }

        // A dispatcher's case's Transform (Identity.Inherit, WriteDispatcher): an Edit listed with the case's own, or a
        // copy as the World has it, of `entity`, the entity said to be of the case's class (purrc keeps the Transform
        // of the prefabs code can reach, and through a plain entity that is all of them).
        static string TransformHanded(Access use, string entity, List<string> edits, HashSet<string> taken)
        {
            string name = "transform";
            for (int n = 2; taken.Contains(name); n++)
                name = "transform" + n;
            taken.Add(name);
            if (use != Access.Write)
                return "world.Get<Transform>(" + entity + ")";
            edits.Add("world.Edit<Transform>(" + entity + ", " + name + ")");
            return name;
        }

        string MovedWords(string name, ExpressionSyntax receiver, bool named = true, string by = null) =>
            $"`{by ?? name}` moves `{receiver}`'s `transform`, which keeps `{code.Said}` on one thread. If that's too slow, send the entity an event{(named ? $" (`{receiver}.{EntityWord}.Send(new ...)`)" : "")} and call `{name}` in its own [On<T>] method.";

        // The same, where the call goes through a function that picks the body by the entity's class (Identity.Inherit,
        // Identity.Interfaces) and a body it may run moves its transform
        void MovedThrough(SyntaxNode call, Dispatcher d, string name, ExpressionSyntax receiver, bool named)
        {
            if (d.MovesBy != null && code != null && Threaded)
                ReportThread(call, "PCS0903", MovedWords(name, receiver, named, $"{d.MovesBy}.{name}"));
        }

        // What the code is told of a call that moves another entity (Costs, PCS0903): by the method's name, where the
        // statement is such a call. Null where it is none.
        string MovedBy(SyntaxNode at)
        {
            var e = at is ExpressionStatementSyntax line ? line.Expression : at as ExpressionSyntax;
            if (e is ConditionalAccessExpressionSyntax maybe)
                e = LastAsked(maybe).WhenNotNull;
            return e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && !method.IsStatic && IsIdentity(method.ContainingType)
                && Known((method.ReducedFrom ?? method).OriginalDefinition) is Facts callee && callee.Transform == Access.Write
                ? method.Name : null;
        }

        // A body that reads what it reaches of another entity reads it here: what the code is told where that keeps it
        // on one thread (a read of a Transform that it changes its own of), by the call's name.
        void ReadsBeyond(SyntaxNode call, List<OwnPart> beyond, Held held, ExpressionSyntax receiver, string name)
        {
            if (code == null || held.Previous)
                return;
            foreach (var b in beyond.Where(b => b.Use == Access.Read))
                ReadsWhatItChanges(call, new Held { Kind = Hold.Reference, Type = b.Type, Transform = b.Type == null, Entity = held.Entity, Variable = held.Variable }, false, by: $"`{name}` reads `{receiver}`'s {(b.Type == null ? "`transform`" : $"`{b.Type.Name}`")}");
        }

        // `target?.Hit(2);`: the call, where the reference names an entity. (Its value, and a field read through
        // `?.`, are in Lowerer.Maybe.cs.)
        string ConditionalCall(ConditionalAccessExpressionSyntax maybe)
        {
            if (code != null && AsStatement(maybe) && !IsSimulatedInterface(model.GetTypeInfo(Strip(maybe.Expression)).Type))
                return ChainedCall(maybe);
            if (code == null || !(maybe.WhenNotNull is InvocationExpressionSyntax call) || !(call.Expression is MemberBindingExpressionSyntax) || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            // `d?.TakeDamage(1);` through an interface: whether the entity is one, then the call (Identity.Interfaces)
            if (IsSimulatedInterface(model.GetTypeInfo(Strip(maybe.Expression)).Type))
                return AsStatement(maybe) && IdentityCall(call, method) is string through ? "if (" + InterfaceThere(maybe.Expression, true) + ") " + through : null;
            // The change its Edit is of (Identity.References), where the statement takes what the call gives
            return HeldOf(maybe.Expression, code) is Held held && held.Kind == Hold.Reference && EditingOf(held) != null ? IdentityCall(call, method) : null;
        }

        // `a?.b?.M();`: the call where each reference before a `?.` names an entity, asked from the left as C# asks; and
        // one of the last's Transform (`target?.transform.Translate(v);`). One that changes the last reference's
        // component is an Edit of that entity (Identity.References), whose block is skipped where it has none: a
        // reference read through one that names nothing is no entity (the World gives zeros for a component an entity
        // lacks), so the Edit's own skip is every test of the chain. Null where it is no such chain (each step a
        // reference, the last the method's).
        string ChainedCall(ConditionalAccessExpressionSyntax maybe)
        {
            var last = LastAsked(maybe);
            if (!IsReference(model.GetTypeInfo(last.Expression).Type) || !(last.WhenNotNull is InvocationExpressionSyntax call) || !IsAskedCall(call)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var asks = HeldOf(last.Expression, code);
            if (asks != null && asks.Kind == Hold.Reference && EditingOf(asks) != null)
                return IdentityCall(call, method);
            // One the code's own entity may lack is changed where it was tested (ConditionalAccess says so)
            if (asks != null && ComponentValue(last.Expression, code) != null || asks?.Kind == Hold.Lookup)
                return null;
            var tests = new List<string>();
            for (var at = maybe; ; at = (ConditionalAccessExpressionSyntax)at.WhenNotNull)
            {
                var on = at.Expression;
                string asked = at == last ? IdentityCall(call, method) : null;
                if (at == last && asked == null)
                    return null;
                // Named once, where the test is all that names it
                var there = at == last && maybe == last && HeldOf(on, code) is Held once && once.Kind == Hold.Reference && !asked.Contains(EntityText(on))
                    ? Tested(IsThere(on, true), null) : Named(on);
                if (there == null)
                    return null;
                if (there.Read != null)
                    return there.Read;
                if (there.There != null)
                    tests.Add(there.There);
                if (at == last)
                    return tests.Count == 0 ? asked : "if (" + string.Join(" && ", tests) + ") " + asked;
            }
        }

        // A call right after a `?.`: of what it asks of, or of its Transform or its object
        bool IsAskedCall(InvocationExpressionSyntax call) =>
            call.Expression is MemberBindingExpressionSyntax
            || call.Expression is MemberAccessExpressionSyntax on && Strip(on.Expression) is MemberBindingExpressionSyntax of
               && model.GetSymbolInfo(of).Symbol is IPropertySymbol p && IsUnity(p.ContainingType) && (p.Name == "transform" || p.Name == "gameObject");

        // `GetComponentInParent<T>()`: the nearest entity that has a T, from this one up its parents.
        string InParent(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            var type = method.TypeArguments[0];
            // Of a collider, the body it is on (Unity.Physics.Kept)
            if (ColliderBody(call, method) is string body)
                return body;
            if (IsMovedBody(type))
                return BodyAbove(type) + "(" + TheWorld(call) + ", " + On(ReceiverOf(call)) + ")";
            if (IsPartAsked(type)) // (a collider, as a search with an argument finds it)
                return ComponentsAround(call, method);
            if (!IsComponentType(type) || !IsIdentity(type) && !IsKeptAlone(type))
                return NotAComponent(call, type, "GetComponentInParent");
            var receiver = ReceiverOf(call);
            string name = "NearestWith" + Qualified(type).Replace(".", "");
            Use(name, said: $"GetComponentInParent<{type.Name}>()", code:
                $"// Unity's GetComponentInParent<{type.Name}>(): the nearest entity with a {type.Name}, from `from` up its parents; none where there is none.\n" +
                $"Entity<{Qualified(type)}> {name}(World world, Entity from)\n" +
                "{\n" +
                "    Entity none = default;\n" +
                "    mut var at = from;\n" +
                $"    while (at != none && !world.Has<{Qualified(type)}>(at))\n" +
                "        at = world.Parent(at);\n" +
                $"    return Entity<{Qualified(type)}>(at);\n" +
                "}\n");
            return name + "(" + TheWorld(call) + ", " + On(receiver) + ")";
        }

        // ---- Loops over FindAll<T>() ----

        void Found(ForEachStatementSyntax loop, bool parallel, bool indexed, int depth)
        {
            var call = FoundSource(loop.Expression, model, out _, out _);
            string type = call == null ? RegistryOf(loop.Expression, model)?.Of.Name ?? "T" : (model.GetSymbolInfo(call).Symbol as IMethodSymbol)?.TypeArguments[0].Name ?? "T";
            // Unity's own spelling of the search (`FindObjectsOfType<Enemy>()`), which says what it costs (Identity.Tags)
            var search = call != null && model.GetSymbolInfo(call).Symbol is IMethodSymbol searched && SearchOf(searched) == Search.All ? searched : null;
            if (!(model.GetDeclaredSymbol(loop) is ILocalSymbol variable) || !code.Found.TryGetValue(variable, out var found))
            {
                if (search != null)
                    NotAComponent(call, search.TypeArguments[0], search.Name);
                else
                    Report(loop.Expression, "PCS0525", $"`FindAll<{type}>()` only finds identities. Derive `{type}` from SimulatedIdentity.");
                return;
            }
            if (search != null)
                SearchCost(call, search, false, type);
            // A component struct's rows are values, read: one that waits, or a call that
            // would change the copy in hand, says what to write
            if (found.Query.Type != null && found.Query.Type.IsValueType && StructRowRefused(loop, variable, found.Query.Type.Name))
                return;
            // A loop that waits goes over the entities there were as it started (`KeptLoop`)
            if (found.Kept)
            {
                KeptLoop(loop, found, parallel, depth);
                return;
            }
            // A method other code calls is handed the query by its caller, which goes through its rows in order
            if (!code.Entry && parallel)
            {
                Report(loop.Expression, "PCS0525", $"`.Parallel()` only works directly in a [Simulate], [On<T>] or [View] method. Move the loop there, or remove `.Parallel()` from `{code.Method.Name}`.");
                return;
            }
            if (parallel)
                atOnce++;
            rowsNow.Add(loop.Identifier.ValueText);
            Embedded((indexed ? "indexed " : "") + (parallel ? "parallel" : "foreach") + " (var " + loop.Identifier.ValueText + " in " + found.Query.Name + ")", loop.Statement, depth);
            rowsNow.RemoveAt(rowsNow.Count - 1);
            if (parallel)
                atOnce--;
        }

        bool StructRowRefused(ForEachStatementSyntax loop, ILocalSymbol variable, string type)
        {
            if (WaitsInside(loop.Statement))
            {
                Report(loop.Expression, "PCS0525", $"This loop waits, and `FindAll<{type}>()` rows only last one tick. Copy what you need into a list first: `var heats = new List<float>(); foreach (var {variable.Name} in FindAll<{type}>()) heats.Add({variable.Name}.heat);`");
                return true;
            }
            foreach (var changed in loop.Statement.Under<InvocationExpressionSyntax>())
            {
                if (!(changed.Expression is MemberAccessExpressionSyntax on) || !(model.GetSymbolInfo(changed).Symbol is IMethodSymbol method) || method.IsStatic || method.IsReadOnly || method.ContainingType?.TypeKind != TypeKind.Struct)
                    continue;
                var root = Strip(on.Expression);
                while (root is MemberAccessExpressionSyntax up)
                    root = Strip(up.Expression);
                if (!(root is IdentifierNameSyntax id) || !Same(model.GetSymbolInfo(id).Symbol, variable) || !(Changes(method, on.Expression) || method.ReturnsVoid))
                    continue;
                Report(changed, "PCS0525", $"`{changed}` changes a copy of the row's {type}. Loop over a `Query<Row>` with a `public Entity entity;` in `Row`, and use `world.Edit(row.entity, (ref {type} changed) => {{ ... }})`.");
                return true;
            }
            return false;
        }

        // How many loops whose rows go at once (`Parallel()`) the code being written is inside
        int atOnce;

        // A loop over FindAll<T>() that waits. Unity's `foreach` over the array `FindObjectsOfType<T>()` handed it goes
        // over that array, whatever is made or destroyed while it waits: so the entities are kept in a list as the
        // loop starts, the task's own until the loop ends, and the loop goes over the list. Each is a reference from
        // there on: read and changed through the World, and gone as any other's is.
        void KeptLoop(ForEachStatementSyntax loop, FoundLoop found, bool parallel, int depth)
        {
            string type = found.Query.Type.Name;
            if (parallel)
            {
                Report(loop.Expression, "PCS0508", $"A `Parallel()` loop can't wait. Remove `Parallel()`.");
                return;
            }
            string name = loop.Identifier.ValueText;
            string list = ChainName(name + "Kept", loop);
            // (a registry's loop is one over a list in C#, which throws once the list has changed while the loop
            // waited, as a registry's does when one of its objects is made or destroyed: Identity.Statics)
            Report(loop.Expression, "PCS0917", KeptHint("`" + type + "`s"));
            Line(depth, "mut List<" + TypeName(found.Query.Type, loop) + "> " + list + " = [];");
            Line(depth, "foreach (var " + name + " in " + found.Query.Name + ") " + list + ".Add(" + name + ".entity);");
            Embedded("foreach (var " + name + " in " + list + ")", loop.Statement, depth);
        }

        // (`those`: what the loop goes over)
        static string KeptHint(string those) =>
            $"This loop waits, so it first copies the {those} into a list. To avoid the copy, wait after the loop.";

        // A method that goes over a query its caller hands it (Identity.Statics, `SharedArguments`), called inside a
        // loop whose rows go at once: purrc lends a query in plain code, and not in a parallel loop's steps.
        void LentAtOnce(Facts callee, SyntaxNode at)
        {
            if (atOnce == 0 || callee.Queries.Count == 0)
                return;
            RefuseAt(at, "PCS0525", $"`{callee.Said}` loops over entities, which can't be done inside a `Parallel()` loop. Store its result before the loop (`var found = {callee.Said}(...);`), or remove `Parallel()`.");
        }

        // `for (int i = 0; i < All.Count; i++)` over a static list every instance adds itself to: a loop through the
        // query, its row named as the loop names `All[i]` (`Creep c = All[i];`), or after the counter where it doesn't.
        bool FoundCounted(ForStatementSyntax loop, int depth)
        {
            if (!(Counted(loop, model, out var index) is ISymbol list) || !registries.ContainsKey(list))
                return false;
            RowAlias(loop, list, index, model, out var alias);
            var row = alias ?? index;
            if (!code.Found.TryGetValue(row, out var found))
                return false;
            Embedded("foreach (var " + row.Name + " in " + found.Query.Name + ")", loop.Statement, depth);
            return true;
        }

        // ---- Making entities ----

        // What the lines after a Spawn set of the new entity: fields of the components it makes, by the creation
        // that makes each; its place, by the call; and the locals that name an entity made this tick.
        readonly Dictionary<SyntaxNode, List<KeyValuePair<string, string>>> setLater = new Dictionary<SyntaxNode, List<KeyValuePair<string, string>>>();
        readonly Dictionary<SyntaxNode, string> placed = new Dictionary<SyntaxNode, string>();
        readonly HashSet<ISymbol> made = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // A making call whose object is kept in a field, made under a test of the maker's own (Made), written once
        // more: as what it is made with where the test is false (MadeAs)
        readonly Dictionary<SyntaxNode, string> madeAs = new Dictionary<SyntaxNode, string>();

        // What a making call is written as, the next time, in place of itself (madeAs). Null for any other call.
        string MadeAs(InvocationExpressionSyntax call)
        {
            if (!madeAs.TryGetValue(call, out var text))
                return null;
            madeAs.Remove(call);
            return text;
        }

        sealed class SetLater
        {
            public INamedTypeSymbol Component;      // Null: the Transform (or Owner when Owner is true)
            public bool Owner;
            public ISymbol Symbol;
            public string Field;
            public ExpressionSyntax Value;
            public CachedModel Model;             // What the value is read with, where it is a called method's (null: the code's own)
            public StatementSyntax At;
            public IfStatementSyntax Under;         // A test of the maker's own it is set under (MakerTested): null, set whatever
            public bool Otherwise;                  // ...in its `else`
        }

        // `body.GiveOwnership(player);` right after a Spawn or an Instantiate: `Owner { player = ... }` on the Spawn.
        readonly Dictionary<SyntaxNode, string> spawnedOwner = new Dictionary<SyntaxNode, string>();

        // `Bullet bullet = made.GetComponent<Bullet>();` right after a making call: the new entity by its Bullet.
        sealed class MadeAlias
        {
            public ILocalSymbol Local;
            public INamedTypeSymbol Component;
            public StatementSyntax Declaration;
        }

        // `var e = Spawn(new Enemy(), new Body()); e.GetComponent<Enemy>().health = 50;`: an entity is made at the
        // end of the tick, so there is none to change on the next line; what the lines right after a Spawn or an
        // Instantiate set is what the entity is made with. Gives how many statements it wrote, or 0.
        int Made(IReadOnlyList<StatementSyntax> statements, int at, int depth)
        {
            int count = SpawnSets(statements, at, out var spawn, out var named, out var sets, out var aliases, out _);
            if (count == 0)
                return 0;
            var method = (IMethodSymbol)model.GetSymbolInfo(spawn).Symbol;
            if (named is ILocalSymbol local)
                made.Add(local);
            foreach (var alias in aliases)
                made.Add(alias.Local);
            if (sets.Count == 0 && count == 1)
                return 0;
            bool prefab = TakesPrefab(spawn, method);
            var arguments = spawn.ArgumentList.Arguments;
            // What the Spawn is made with: the sets, each where it is in the lines (the last of a field's is kept)
            void apply(IEnumerable<SetLater> these)
            {
                prefabSets.Remove(spawn);
                placed.Remove(spawn);
                spawnedOwner.Remove(spawn);
                foreach (var argument in arguments)
                    setLater.Remove(Strip(argument.Expression));
                foreach (var set in these)
                {
                    From(set.At);
                    if (set.Owner)
                    {
                        string player = MadeValue(set);
                        if (!prefab && arguments.Select(a => Strip(a.Expression)).FirstOrDefault(a => IsPurr(model.GetTypeInfo(a).Type, "Owner")) is ExpressionSyntax existingOwner)
                        {
                            if (!setLater.TryGetValue(existingOwner, out var ownerLater))
                                setLater[existingOwner] = ownerLater = new List<KeyValuePair<string, string>>();
                            ownerLater.RemoveAll(entry => entry.Key == "player");
                            ownerLater.Add(new KeyValuePair<string, string>("player", player));
                        }
                        else
                        {
                            spawnedOwner[spawn] = player;
                        }
                        continue;
                    }
                    if (set.Component == null)
                    {
                        if (prefab)
                            Set(spawn, null, set.Field, MadeValue(set));
                        else
                            placed[spawn] = (placed.TryGetValue(spawn, out var place) ? place + ", " : "") + Word(set.Field) + " = " + MadeValue(set);
                        continue;
                    }
                    string kind = FieldKind(set.Symbol);
                    if (kind == "unity")
                        RefuseAt(set.At, "PCS0510", NotMade(set.Field, set.Symbol));
                    if (kind != "state" && kind != "local" && kind != "prefab")
                        continue;
                    string value = MadeValue(set);
                    // Made from a prefab: set over what the prefab's component has
                    if (prefab)
                    {
                        Set(spawn, set.Component, set.Field, value);
                        continue;
                    }
                    var creation = arguments.Select(a => Strip(a.Expression)).FirstOrDefault(a => Same(model.GetTypeInfo(a).Type, set.Component));
                    if (creation == null)
                    {
                        RefuseAt(set.At, "PCS0524", $"`{set.Field}` can't be set, because this Spawn makes no `{set.Component.Name}`. Add `new {set.Component.Name}()` to the Spawn.");
                        continue;
                    }
                    if (!setLater.TryGetValue(creation, out var later))
                        setLater[creation] = later = new List<KeyValuePair<string, string>>();
                    later.RemoveAll(entry => entry.Key == set.Field);
                    later.Add(new KeyValuePair<string, string>(set.Field, value));
                }
            }
            // Made and set in one line, with no name, the call is the statement; and so is one whose name nothing
            // uses after, which is no local in Purr. (One kept in a field, or a local declared before, is kept as
            // written.)
            bool after(ISymbol symbol) => statements[at].Parent.Under<IdentifierNameSyntax>()
                .Any(id => id.SpanStart > statements[at + count - 1].Span.End && id.Identifier.ValueText == symbol.Name && Same(model.GetSymbolInfo(id).Symbol, symbol));
            var kept = named == null ? new List<MadeAlias>() : aliases.Where(alias => after(alias.Local) || NamedByMadeTurns(spawn, alias.Local)).ToList();
            bool alone = named == null || statements[at] is LocalDeclarationStatementSyntax && kept.Count == 0 && !after(named) && !NamedByMadeTurns(spawn, named);
            if (alone)
                spawnStatements.Add(spawn);
            // Under a test of the maker's own (SpawnSets, MakerTested), made on each side of it: what it is made with
            // where the test is false first
            var test = sets.Select(s => s.Under).FirstOrDefault(u => u != null);
            string otherwise = null;
            if (test != null)
            {
                apply(sets.Where(s => s.Under == null || s.Otherwise));
                From(statements[at]);
                otherwise = Expression(spawn);
            }
            apply(sets.Where(s => s.Under == null || !s.Otherwise));
            From(statements[at]);
            if (alone && test != null)
            {
                Line(depth, "if (" + Expression(test.Condition) + ")");
                Line(depth + 1, Expression(spawn) + ";");
                Line(depth, "else");
                Line(depth + 1, otherwise + ";");
            }
            else if (alone)
            {
                Line(depth, Expression(spawn) + ";");
            }
            else if (test == null)
            {
                Statement(statements[at], depth);
            }
            // Kept, it is made on each side of the test, into the name (`mut Entity<Unit> unit = default;` first,
            // where it is declared): a Spawn is a statement's, which only one side of a `?:` would run
            else if (statements[at] is LocalDeclarationStatementSyntax declaration && named is ILocalSymbol holder)
            {
                string name = declaration.Declaration.Variables[0].Identifier.ValueText;
                Line(depth, "mut " + TypeOf(holder, holder.Type, declaration.Declaration.Type) + " " + name + " = default;");
                Line(depth, "if (" + Expression(test.Condition) + ")");
                Line(depth + 1, name + " = " + Expression(spawn) + ";");
                Line(depth, "else");
                Line(depth + 1, name + " = " + otherwise + ";");
            }
            else
            {
                Line(depth, "if (" + Expression(test.Condition) + ")");
                Line(depth, "{");
                Statement(statements[at], depth + 1);
                Line(depth, "}");
                Line(depth, "else");
                Line(depth, "{");
                madeAs[spawn] = otherwise;
                Statement(statements[at], depth + 1);
                Line(depth, "}");
            }
            if (named == null)
                return count;
            // ...and so is a name for one of its components (`Bullet bullet = made.GetComponent<Bullet>();`)
            foreach (var alias in kept)
                Statement(alias.Declaration, depth);
            WriteMadeTurns(spawn, depth); // ...and a turn off among its lines, after them (Identity.Active.Pool)
            return count;
        }

        // A value the new object is made with, read where it is written: in the maker's code, or, for a constant of a
        // called method's (`state = UnitState.Moving;`), in that method's.
        string MadeValue(SetLater set)
        {
            if (set.Model == null || set.Model == model)
                return Expression(set.Value);
            var saved = model;
            model = set.Model;
            try
            {
                return Expression(set.Value);
            }
            finally
            {
                model = saved;
            }
        }

        void Set(InvocationExpressionSyntax spawn, INamedTypeSymbol component, string field, string value)
        {
            if (!prefabSets.TryGetValue(spawn, out var sets))
                prefabSets[spawn] = sets = new List<SpawnSet>();
            sets.Add(new SpawnSet { Component = component, Field = field, Value = value });
        }

        // The statements from `at` that make an entity and set its values: `var e = Spawn(...);` (or
        // `held = Instantiate(...);`, a field or a local declared before) and the lines right after that set a field
        // of a component of `e`, or of its transform, to a value that can be worked out in the Spawn. A line that
        // names one of its components (`Bullet bullet = e.GetComponent<Bullet>();`) is among them, and what is set
        // through that name; so is a call of a method of the new object's that only sets its fields
        // (`bullet.Seek(target);`, MethodSets), and such lines under a test of whether the new object has what it is
        // made with (`if (bullet != null) ...`). Gives how many statements they are, the first counted, or 0 where
        // `at` makes none; `skipped`, what of them the study passes over (a set's place, a call's method, a test).
        // Read with `model`, which the study sets to the method's own while it asks.
        int SpawnSets(IReadOnlyList<StatementSyntax> statements, int at, out InvocationExpressionSyntax spawn, out ISymbol named, out List<SetLater> sets, out List<MadeAlias> aliases,
            out List<SyntaxNode> skipped)
        {
            spawn = null;
            named = null;
            sets = null;
            aliases = null;
            skipped = null;
            ExpressionSyntax value;
            ISymbol declared;
            switch (statements[at])
            {
                case LocalDeclarationStatementSyntax declaration when declaration.Declaration.Variables.Count == 1 && declaration.Declaration.Variables[0].Initializer != null:
                    value = declaration.Declaration.Variables[0].Initializer.Value;
                    declared = model.GetDeclaredSymbol(declaration.Declaration.Variables[0]) as ILocalSymbol;
                    break;
                case ExpressionStatementSyntax line when line.Expression is AssignmentExpressionSyntax kept && kept.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    && (Strip(kept.Left) is IdentifierNameSyntax || Strip(kept.Left) is MemberAccessExpressionSyntax own && own.Expression is ThisExpressionSyntax):
                    value = kept.Right;
                    declared = model.GetSymbolInfo(Strip(kept.Left)).Symbol;
                    if (!(declared is ILocalSymbol || (declared is IFieldSymbol || declared is IPropertySymbol auto && IsAutoProperty(auto)) && !declared.IsStatic && IsIdentity(declared.ContainingType)))
                        return 0;
                    break;
                // `Instantiate(shotPrefab).GetComponent<Body>().velocity = aim;`: made and set in one line
                case ExpressionStatementSyntax line when line.Expression is AssignmentExpressionSyntax direct && direct.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    && Strip(direct.Left) is MemberAccessExpressionSyntax of && SetOfMade(of, direct.Right, line, out spawn, out var only) && !effectCalls.Contains(spawn):
                    sets = new List<SetLater> { only };
                    aliases = new List<MadeAlias>();
                    skipped = new List<SyntaxNode> { direct.Left };
                    return 1;
                // `Instantiate(playerPrefab, at, rot).GiveOwnership(e.player);`: made and owned in one line
                case ExpressionStatementSyntax line when Strip(line.Expression) is InvocationExpressionSyntax directCall
                    && directCall.Expression is MemberAccessExpressionSyntax ofCall
                    && model.GetSymbolInfo(directCall).Symbol is IMethodSymbol directMethod
                    && ApiOf(directMethod) == Api.GiveOwnership
                    && directCall.ArgumentList.Arguments.Count == 1
                    && directCall.ArgumentList.Arguments[0].RefKindKeyword.IsKind(SyntaxKind.None)
                    && MakingCall(ofCall.Expression, out _) is InvocationExpressionSyntax madeDirect && !effectCalls.Contains(madeDirect)
                    && !CallsCode(directCall.ArgumentList.Arguments[0].Expression) && !Writes(directCall.ArgumentList.Arguments[0].Expression).Any():
                    spawn = madeDirect;
                    sets = new List<SetLater> { new SetLater { Owner = true, Value = directCall.ArgumentList.Arguments[0].Expression, At = line } };
                    aliases = new List<MadeAlias>();
                    skipped = new List<SyntaxNode> { directCall.Expression };
                    return 1;
                default:
                    return 0;
            }
            if (declared == null)
                return 0;
            // `Spawn(...).GetComponent<Enemy>()` names the new entity by its Enemy
            var call = MakingCall(value, out _);
            if (call == null || effectCalls.Contains(call)) // (an effect makes no entity: a shown line, Identity.Effects)
                return 0;
            // Kept in a field, an entity made from components is written as it was: its lines stay where they are
            if (!(declared is ILocalSymbol) && !TakesPrefab(call, (IMethodSymbol)model.GetSymbolInfo(call).Symbol))
                return 0;
            spawn = call;
            named = declared;
            var made = spawn;
            var also = aliases = new List<MadeAlias>();
            bool parented = false, placed = false;
            if (model.GetSymbolInfo(spawn).Symbol is IMethodSymbol making && making.Name == "Instantiate")
            {
                parented = making.Parameters.Take(spawn.ArgumentList.Arguments.Count).Any(p => p.Name == "parent");
                placed = making.Parameters.Take(spawn.ArgumentList.Arguments.Count).Any(p => p.Name == "position");
            }

            bool isNamed(ExpressionSyntax e) => e != null && (Strip(e) is IdentifierNameSyntax || Strip(e) is MemberAccessExpressionSyntax own && own.Expression is ThisExpressionSyntax)
                && Same(model.GetSymbolInfo(Strip(e)).Symbol, declared);
            MadeAlias aliasOf(ExpressionSyntax e) => e != null && Strip(e) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local ? also.FirstOrDefault(a => Same(a.Local, local)) : null;
            // The component of the new object a name for it is (`e`, `bullet`, `e.GetComponent<Bullet>()`): null for any
            // other value
            INamedTypeSymbol componentOf(ExpressionSyntax on)
            {
                on = Strip(on);
                INamedTypeSymbol component = null;
                if (isNamed(on))
                    component = TypeHeld(declared) as INamedTypeSymbol;
                else if (aliasOf(on) is MadeAlias through)
                    component = through.Component;
                else if (on is InvocationExpressionSyntax get && model.GetSymbolInfo(get).Symbol is IMethodSymbol asked && ApiOf(asked) == Api.GetComponent && isNamed(ReceiverOf(get)))
                    component = asked.TypeArguments[0] as INamedTypeSymbol;
                return component != null && IsIdentity(component) ? component : null;
            }
            bool namesMade(SyntaxNode value) => value.DescendantNodesAndSelf().Any(n => n is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ISymbol read && (Same(read, declared) || also.Any(a => Same(a.Local, read))));
            var found = sets = new List<SetLater>();
            var passed = skipped = new List<SyntaxNode>();

            // `e.GetComponent<Enemy>().health = 50;`, `e.transform.position = at;`
            bool takeSet(StatementSyntax statement)
            {
                if (!(statement is ExpressionStatementSyntax line) || !(line.Expression is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression)
                    || !(Strip(set.Left) is MemberAccessExpressionSyntax target) || namesMade(set.Right))
                    return false;
                var field = model.GetSymbolInfo(target).Symbol;
                var on = Strip(target.Expression);
                // ...and a property with code is set by its code, once the entity is there
                if (!(field is IFieldSymbol || field is IPropertySymbol) || field.IsStatic || HasCode(field))
                    return false;
                // A value moves into the Spawn only where working it out there is the same: it calls no code of the
                // game's and changes nothing
                if (CallsCode(set.Right) || Writes(set.Right).Any() || Strip(set.Right) is AssignmentExpressionSyntax)
                    return false;
                if (IsIdentity(field.ContainingType))
                {
                    var component = componentOf(on);
                    if (component == null)
                        return false;
                    // The value this takes the place of was worked out too: one that calls code stays where it is
                    var before = made.ArgumentList.Arguments.Select(a => Strip(a.Expression)).OfType<BaseObjectCreationExpressionSyntax>().FirstOrDefault(c => Same(model.GetTypeInfo(c).Type, component));
                    if (before?.Initializer != null && before.Initializer.Expressions.OfType<AssignmentExpressionSyntax>()
                            .Any(first => first.Left is IdentifierNameSyntax name && name.Identifier.ValueText == field.Name && (CallsCode(first.Right) || Writes(first.Right).Any())))
                        return false;
                    found.Add(new SetLater { Component = component, Symbol = field, Field = field.Name, Value = set.Right, At = line });
                }
                else if (IsUnity(field.ContainingType) && field.ContainingType.Name == "Transform" && on is MemberAccessExpressionSyntax transform && transform.Name.Identifier.ValueText == "transform"
                         && (isNamed(transform.Expression) || aliasOf(transform.Expression) != null)
                         && (field.Name == "localPosition" || field.Name == "localRotation" || field.Name == "localScale" || field.Name == "position" || field.Name == "rotation"))
                {
                    // A new entity has no parent, so its place in the world is its own. One put under a parent
                    // keeps the place it is made with (`localPosition`) where the Instantiate gave it none; its
                    // place in the world is worked out once it is there, which a line after the tick does
                    bool world = field.Name == "position" || field.Name == "rotation";
                    if (parented && (world || placed))
                        return false;
                    found.Add(new SetLater { Field = field.Name == "position" ? "localPosition" : field.Name == "rotation" ? "localRotation" : field.Name, Value = set.Right, At = line });
                }
                else
                {
                    return false;
                }
                passed.Add(set.Left);
                return true;
            }

            // `bullet.Seek(target);`: a method of the new object's whose body only sets its fields (MethodSets)
            bool takeCall(StatementSyntax statement)
            {
                if (!(statement is ExpressionStatementSyntax line) || !(Strip(line.Expression) is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax access)
                    || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !(componentOf(access.Expression) is INamedTypeSymbol component))
                    return false;
                // Its arguments are worked out in the Spawn, as a set's value is
                if (call.ArgumentList.Arguments.Any(a => !a.RefKindKeyword.IsKind(SyntaxKind.None) || namesMade(a.Expression) || CallsCode(a.Expression) || Writes(a.Expression).Any()))
                    return false;
                var those = MethodSets(call, method, component, line, parented, placed, out _);
                if (those == null)
                    return false;
                found.AddRange(those);
                passed.Add(call.Expression);
                return true;
            }

            // `body.GiveOwnership(e.player);`: attaches `Owner { player = e.player }` as part of the Spawn
            bool takeOwner(StatementSyntax statement)
            {
                if (!(statement is ExpressionStatementSyntax line) || !(Strip(line.Expression) is InvocationExpressionSyntax call) || !(call.Expression is MemberAccessExpressionSyntax access)
                    || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || ApiOf(method) != Api.GiveOwnership || call.ArgumentList.Arguments.Count != 1)
                    return false;
                // An owner is the entity's, whichever of its classes names it: `made.GetComponent<SimulatedIdentity>()`, for
                // a prefab whose class the maker doesn't know, is the new object too
                bool anyIdentity = Strip(access.Expression) is InvocationExpressionSyntax any && model.GetSymbolInfo(any).Symbol is IMethodSymbol got
                    && ApiOf(got) == Api.GetComponent && isNamed(ReceiverOf(any));
                if (!anyIdentity && !isNamed(access.Expression) && aliasOf(access.Expression) == null && componentOf(access.Expression) == null)
                    return false;
                var arg = call.ArgumentList.Arguments[0];
                if (!arg.RefKindKeyword.IsKind(SyntaxKind.None) || namesMade(arg.Expression) || CallsCode(arg.Expression) || Writes(arg.Expression).Any())
                    return false;
                found.Add(new SetLater { Owner = true, Value = arg.Expression, At = line });
                passed.Add(call.Expression);
                return true;
            }

            // `if (bullet != null) { ... }`, with no `else`, where the new object surely has the class it tests: what
            // the test guards, as if it were written alone
            bool takeTested(StatementSyntax statement)
            {
                if (!(statement is IfStatementSyntax test) || test.Else != null || !(MadeTested(test.Condition) is ExpressionSyntax tested)
                    || !(componentOf(tested) is INamedTypeSymbol has) || !SurelyHas(made, has))
                    return false;
                var guarded = test.Statement is BlockSyntax block ? block.Statements.ToList() : new List<StatementSyntax> { test.Statement };
                int setsBefore = found.Count, skipsBefore = passed.Count;
                foreach (var each in guarded)
                    if (!takeSet(each) && !takeCall(each) && !takeOwner(each))
                    {
                        found.RemoveRange(setsBefore, found.Count - setsBefore);
                        passed.RemoveRange(skipsBefore, passed.Count - skipsBefore);
                        return false;
                    }
                passed.Add(test.Condition);
                return true;
            }

            // `if (rallyPoint != null) unit.MoveTo(rallyPoint.position);`: what the new object is made with under a
            // test of the maker's own, which the test can ask before the Spawn (MakerTestOff); one such test, its
            // `else` too. The Spawn is written on each side of it (Made)
            IfStatementSyntax makerTest = null;
            bool takeMakerTested(StatementSyntax statement)
            {
                if (makerTest != null || !(statement is IfStatementSyntax test) || MakerTestOff(test, made, namesMade) != null)
                    return false;
                int setsBefore = found.Count, skipsBefore = passed.Count;
                bool takeAll(StatementSyntax part, bool otherwise)
                {
                    int from = found.Count;
                    foreach (var each in part is BlockSyntax block ? block.Statements.ToList() : new List<StatementSyntax> { part })
                        if (!takeSet(each) && !takeCall(each) && !takeOwner(each))
                            return false;
                    for (int i = from; i < found.Count; i++)
                    {
                        found[i].Under = test;
                        found[i].Otherwise = otherwise;
                    }
                    return true;
                }
                if (!takeAll(test.Statement, false) || test.Else != null && !takeAll(test.Else.Statement, true))
                {
                    found.RemoveRange(setsBefore, found.Count - setsBefore);
                    passed.RemoveRange(skipsBefore, passed.Count - skipsBefore);
                    return false;
                }
                makerTest = test;
                return true;
            }

            int count = 1;
            for (; at + count < statements.Count; count++)
            {
                if (statements[at + count] is LocalDeclarationStatementSyntax names && names.Declaration.Variables.Count == 1 && names.Declaration.Variables[0].Initializer?.Value is ExpressionSyntax from
                    && Strip(from) is InvocationExpressionSyntax its && model.GetSymbolInfo(its).Symbol is IMethodSymbol asks && ApiOf(asks) == Api.GetComponent && isNamed(ReceiverOf(its))
                    && asks.TypeArguments[0] is INamedTypeSymbol part && IsIdentity(part) && model.GetDeclaredSymbol(names.Declaration.Variables[0]) is ILocalSymbol alias)
                {
                    also.Add(new MadeAlias { Local = alias, Component = part, Declaration = names });
                    continue;
                }
                if (!takeSet(statements[at + count]) && !takeCall(statements[at + count]) && !takeOwner(statements[at + count]) && !takeTested(statements[at + count]) && !takeMakerTested(statements[at + count])
                    && !MadeTurnedOff(statements[at + count], made, e => isNamed(e) || aliasOf(e) != null)) // (a pool filling itself: Identity.Active.Pool)
                    break;
            }
            MadeTurnedOffLater(statements, at + count, made, e => isNamed(e) || aliasOf(e) != null); // (...and one turned off further on)
            return count;
        }

        // What a test asks of whether it is there: `x != null`, `null != x`, `x` (a Unity object's own test). Null for
        // any other test.
        static ExpressionSyntax MadeTested(ExpressionSyntax condition)
        {
            condition = Strip(condition);
            if (condition is BinaryExpressionSyntax b && b.IsKind(SyntaxKind.NotEqualsExpression))
            {
                if (Strip(b.Right).IsKind(SyntaxKind.NullLiteralExpression))
                    return b.Left;
                if (Strip(b.Left).IsKind(SyntaxKind.NullLiteralExpression))
                    return b.Right;
                return null;
            }
            return condition is IdentifierNameSyntax ? condition : null;
        }

        // Why a test among the lines right after a making call can't say what the new object is made with
        // (`if (rallyPoint != null) unit.MoveTo(rallyPoint.position);`), the rest of a sentence that starts "this
        // one's test"; null where it can. The Spawn is written on each side of it, so the test is asked first: it
        // reads nothing of the new object, calls no code and changes nothing, and nor do the Spawn's own arguments.
        string MakerTestOff(IfStatementSyntax test, InvocationExpressionSyntax spawn, Func<SyntaxNode, bool> namesMade)
        {
            string asked = Brief(test.Condition);
            if (namesMade(test.Condition))
                return $"`{asked}` reads the new object, which isn't there yet. Test something else (`if (rallyPoint != null)`), or do this in the object's own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.";
            if (CallsCode(test.Condition) || Writes(test.Condition).Any())
                return $"`{asked}` calls code or changes something. Store its result before the Spawn: `bool rally = ...;`";
            if (spawn != null && spawn.ArgumentList.Arguments.Any(a => CallsCode(a.Expression) || Writes(a.Expression).Any()))
                return $"`{asked}` can't be tested here because the Spawn's arguments call code. Store them before the Spawn: `var at = ...;`";
            return null;
        }

        // Whether what a making call makes surely has a component of `component`'s class: it is made with one (a
        // `new` of it, or of a class under it), or from a prefab whose class is it or under it (a `Prefab<Shot>`,
        // whose field the bake fills with such prefabs alone).
        bool SurelyHas(InvocationExpressionSyntax made, INamedTypeSymbol component)
        {
            if (!(model.GetSymbolInfo(made).Symbol is IMethodSymbol method))
                return false;
            if (TakesPrefab(made, method))
                return made.ArgumentList.Arguments.Count > 0 && PrefabClassOf(made.ArgumentList.Arguments[0].Expression, model) is INamedTypeSymbol root && IsUnder(root, component);
            return made.ArgumentList.Arguments.Any(a => model.GetTypeInfo(Strip(a.Expression)).Type is INamedTypeSymbol given && IsIdentity(given) && IsUnder(given, component));
        }

        // The sets a call of a method of the new object's is, on the lines right after the making call
        // (`bullet.Seek(target);`, `unit.MoveTo(rally);`): where the body that runs for it does nothing but set the
        // object's own fields, or its place, each to one of the method's parameters or a constant, the call is those
        // sets, with the call's arguments for the parameters, made with the object. Null for any other method, with
        // `why`, the rest of a sentence that starts with its name (said where its call is refused: JustMade).
        List<SetLater> MethodSets(InvocationExpressionSyntax call, IMethodSymbol method, INamedTypeSymbol component, StatementSyntax at, bool parented, bool placed, out string why)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            why = null;
            if (method.IsStatic || !IsIdentity(method.ContainingType) || !IsUnder(component, method.ContainingType))
            {
                why = "isn't the object's own method";
                return null;
            }
            // The body that runs for it: one no class under the object's overrides
            if (Overridable(method))
            {
                if (Inherits && Overriders(method, component).Count > 0)
                {
                    why = $"is overridden in a class under `{component.Name}`";
                    return null;
                }
                method = Resolve(component, method);
            }
            if (!method.ReturnsVoid || method.IsAsync || method.IsGenericMethod)
            {
                why = method.ReturnsVoid ? "is generic or waits" : "returns a value";
                return null;
            }
            var syntax = method.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<MethodDeclarationSyntax>().FirstOrDefault(s => s.Body != null || s.ExpressionBody != null);
            if (syntax == null)
            {
                why = "has no code the simulation can read";
                return null;
            }
            var m = ModelOf(syntax.SyntaxTree);
            var lines = syntax.ExpressionBody != null
                ? new List<(SyntaxNode Line, ExpressionSyntax Done)> { (syntax.ExpressionBody.Expression, syntax.ExpressionBody.Expression) }
                : syntax.Body.Statements.Select(s => ((SyntaxNode)s, s is ExpressionStatementSyntax e ? e.Expression : null)).ToList();
            var list = new List<SetLater>();
            foreach (var (line, done) in lines)
            {
                if (done == null || !(Strip(done) is AssignmentExpressionSyntax set) || !set.IsKind(SyntaxKind.SimpleAssignmentExpression))
                {
                    why = $"does more than set the object's fields (`{Brief(line)}`)";
                    return null;
                }
                // What it sets: a field of the object's own (`target = _target;`, `this.target = ...`), or its place
                var left = Strip(set.Left);
                var target = m.GetSymbolInfo(left).Symbol;
                bool own = left is IdentifierNameSyntax || left is MemberAccessExpressionSyntax self && Strip(self.Expression) is ThisExpressionSyntax;
                var later = new SetLater { At = at };
                if (own && (target is IFieldSymbol || target is IPropertySymbol auto && IsAutoProperty(auto)) && !target.IsStatic && IsIdentity(target.ContainingType))
                {
                    later.Component = target.ContainingType;
                    later.Symbol = target;
                    later.Field = target.Name;
                }
                else if (left is MemberAccessExpressionSyntax place && target is IPropertySymbol member && IsUnity(member.ContainingType) && member.ContainingType.Name == "Transform"
                         && OwnTransform(place.Expression, m)
                         && (member.Name == "localPosition" || member.Name == "localRotation" || member.Name == "localScale" || member.Name == "position" || member.Name == "rotation"))
                {
                    // As where the lines set it (SpawnSets): its place in the world is its own unless it is put under
                    // a parent
                    bool world = member.Name == "position" || member.Name == "rotation";
                    if (parented && (world || placed))
                    {
                        why = $"sets `{set.Left}` on an object with a parent";
                        return null;
                    }
                    later.Field = member.Name == "position" ? "localPosition" : member.Name == "rotation" ? "localRotation" : member.Name;
                }
                else
                {
                    why = $"sets `{set.Left}`, which isn't the object's own field";
                    return null;
                }
                // To what: one of its parameters, as the call hands it, or a constant
                var right = Strip(set.Right);
                if (m.GetSymbolInfo(right).Symbol is IParameterSymbol parameter && Same(parameter.ContainingSymbol, method))
                {
                    var argument = ArgumentFor(call, parameter);
                    if (argument != null)
                        later.Value = argument;
                    else if (parameter.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is ParameterSyntax declared && declared.Default != null)
                    {
                        later.Value = declared.Default.Value;
                        later.Model = m;
                    }
                    else
                    {
                        why = $"sets `{set.Left}` to `{parameter.Name}`, which this call doesn't pass one by one";
                        return null;
                    }
                }
                else if (m.GetConstantValue(right).HasValue || right is LiteralExpressionSyntax || right is DefaultExpressionSyntax)
                {
                    later.Value = right;
                    later.Model = m;
                }
                else
                {
                    why = $"sets `{set.Left}` to `{set.Right}`, which isn't a parameter or a constant";
                    return null;
                }
                list.Add(later);
            }
            return list;
        }

        // `transform` or `this.transform` of the code's own object.
        static bool OwnTransform(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            bool named = e is IdentifierNameSyntax id && id.Identifier.ValueText == "transform"
                || e is MemberAccessExpressionSyntax of && Strip(of.Expression) is ThisExpressionSyntax && of.Name.Identifier.ValueText == "transform";
            return named && m.GetSymbolInfo(e).Symbol is IPropertySymbol property && IsUnity(property.ContainingType);
        }

        // The argument a call hands a parameter: by its name, or in its place. Null where it hands none (the
        // parameter's default), or several (`params`).
        static ExpressionSyntax ArgumentFor(InvocationExpressionSyntax call, IParameterSymbol parameter)
        {
            if (parameter.IsParams)
                return null;
            foreach (var argument in call.ArgumentList.Arguments)
                if (argument.NameColon != null && argument.NameColon.Name.Identifier.ValueText == parameter.Name)
                    return argument.Expression;
            var placed = call.ArgumentList.Arguments.TakeWhile(a => a.NameColon == null).ToList();
            return parameter.Ordinal < placed.Count ? placed[parameter.Ordinal].Expression : null;
        }

        // A field of the object a making call gives, set where it is made, with no name between: the new object's
        // own (`Instantiate(enemyPrefab).health`), one of its components' (`Instantiate(shotPrefab).GetComponent<Body>().velocity`,
        // `Spawn(new Enemy()).GetComponent<Enemy>().health`) or its place (`Instantiate(shotPrefab).transform.localPosition`).
        // The value is worked out where the line has it: after the call's own arguments, as C# does.
        bool SetOfMade(MemberAccessExpressionSyntax target, ExpressionSyntax value, StatementSyntax at, out InvocationExpressionSyntax spawn, out SetLater set)
        {
            spawn = null;
            set = null;
            var field = model.GetSymbolInfo(target).Symbol;
            // A property with code is set by its code, once the entity is there: no value of the Spawn's
            if (!(field is IFieldSymbol || field is IPropertySymbol) || field.IsStatic || HasCode(field))
                return false;
            var on = Strip(target.Expression);
            if (IsIdentity(field.ContainingType))
            {
                var call = MakingCall(on, out var asked);
                var component = asked ?? (call == null ? null : model.GetTypeInfo(on).Type as INamedTypeSymbol);
                if (call == null || component == null || !IsIdentity(component))
                    return false;
                // A value the Spawn's own braces work out with the game's code stays theirs: this line is refused
                var before = call.ArgumentList.Arguments.Select(a => Strip(a.Expression)).OfType<BaseObjectCreationExpressionSyntax>().FirstOrDefault(c => Same(model.GetTypeInfo(c).Type, component));
                if (before?.Initializer != null && before.Initializer.Expressions.OfType<AssignmentExpressionSyntax>()
                        .Any(first => first.Left is IdentifierNameSyntax name && name.Identifier.ValueText == field.Name && (CallsCode(first.Right) || Writes(first.Right).Any())))
                    return false;
                spawn = call;
                set = new SetLater { Component = component, Symbol = field, Field = field.Name, Value = value, At = at };
                return true;
            }
            if (IsUnity(field.ContainingType) && field.ContainingType.Name == "Transform" && on is MemberAccessExpressionSyntax transform && transform.Name.Identifier.ValueText == "transform"
                && MakingCall(transform.Expression, out _) is InvocationExpressionSyntax placing
                && (field.Name == "localPosition" || field.Name == "localRotation" || field.Name == "localScale" || field.Name == "position" || field.Name == "rotation"))
            {
                // As in the lines after a making call (SpawnSets): the place in the world is the new entity's own
                // unless it is put under a parent
                bool parented = false, placed = false;
                if (model.GetSymbolInfo(placing).Symbol is IMethodSymbol making && making.Name == "Instantiate")
                {
                    parented = making.Parameters.Take(placing.ArgumentList.Arguments.Count).Any(p => p.Name == "parent");
                    placed = making.Parameters.Take(placing.ArgumentList.Arguments.Count).Any(p => p.Name == "position");
                }
                bool world = field.Name == "position" || field.Name == "rotation";
                if (parented && (world || placed))
                    return false;
                spawn = placing;
                set = new SetLater { Field = field.Name == "position" ? "localPosition" : field.Name == "rotation" ? "localRotation" : field.Name, Value = value, At = at };
                return true;
            }
            return false;
        }

        // The fields the lines right after an `Instantiate` set of the object it makes, each with the first such line
        readonly Dictionary<ISymbol, StatementSyntax> setWhereMade = new Dictionary<ISymbol, StatementSyntax>(SymbolEqualityComparer.Default);

        // The methods a Spawn took as its sets somewhere (`bullet.Seek(target);`, MethodSets), or that are refused
        // there (MadeCallRefused): their code is those sets, made with the object, or the refusal says what to write,
        // and none is plain C# (Plain); a call of one from plain C# still changes the simulation's state on this
        // machine alone (PlainCalls).
        readonly HashSet<IMethodSymbol> madeCalls = new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default);

        void NoteMadeCalls(List<SyntaxNode> skipped)
        {
            foreach (var node in skipped)
                if (node.Parent is InvocationExpressionSyntax call && call.Expression == node && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsIdentity(method.ContainingType))
                    madeCalls.Add(method.OriginalDefinition);
        }

        // Unity runs a new object's `Awake` and `OnEnable` inside `Instantiate`, before the line after it: there they
        // read the prefab's own values, and what they set the maker's next lines set over. Here what the lines right
        // after set is what the object is made with, and its `Awake` runs as the tick ends: it reads what was set,
        // and what it sets is set over the maker's. Said once for each such field an `Awake` or an `OnEnable` of the
        // simulation's names in its own lines (what it calls is not followed), by what its first naming does.
        // `Start` runs after the maker's lines in both. Of Unity's names only: a handler of `EarlySpawned` or `Enabled`
        // under a name of its own says it runs as the entity is made, which has no `Instantiate` to run inside
        void WokenWithValues()
        {
            if (setWhereMade.Count == 0)
                return;
            foreach (var f in facts.Values.Where(f => f.Entry && f.Syntax != null && Has(f.Method, "On") && (f.Method.Name == "Awake" || f.Method.Name == "OnEnable") && MessageOf(f.Method) == f.Method.Name).ToList())
            {
                var said = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
                foreach (var name in f.Syntax.Under<IdentifierNameSyntax>())
                {
                    if (!(f.Model.GetSymbolInfo(name).Symbol is ISymbol field) || !setWhereMade.TryGetValue(field, out var set))
                        continue;
                    // The object's own, `health` or `this.health`
                    var whole = name.Parent is MemberAccessExpressionSyntax access && access.Name == name ? access : (ExpressionSyntax)name;
                    if (whole is MemberAccessExpressionSyntax of && !(of.Expression is ThisExpressionSyntax))
                        continue;
                    if (!said.Add(field))
                        continue;
                    var where = set.GetLocation().GetLineSpan();
                    string maker = $"after this object's `Instantiate` ({System.IO.Path.GetFileName(where.Path)} line {where.StartLinePosition.Line + 1})";
                    // Set whole, the value given here is the one kept; anything else reads the maker's
                    if (whole.Parent is AssignmentExpressionSyntax given && given.Left == whole && given.IsKind(SyntaxKind.SimpleAssignmentExpression))
                        Report(name, "PCS0912", $"`{field.Name}` is also set {maker}. The value set here wins, unlike in Unity, because `{f.Method.Name}` runs as the tick ends. To keep the other value, don't set it here.");
                    else
                        Report(name, "PCS0912", $"`{field.Name}` is set {maker}, and `{f.Method.Name}` reads that value here. In Unity it would read the prefab's value. To read the prefab's, keep it in a separate field.");
                }
            }
        }

        // A method called for an entity a Spawn of this method made, which the Spawn didn't take as its sets
        // (SpawnSets): why, and what to write. False where `at` is no such call.
        bool MadeCallRefused(SyntaxNode at, ILocalSymbol local)
        {
            bool calledOn(InvocationExpressionSyntax c) => c.Expression is MemberAccessExpressionSyntax access && Strip(access.Expression) is IdentifierNameSyntax name
                && Same(model.GetSymbolInfo(name).Symbol, local);
            // (`at` is the name, or the first statement of the lines an Edit of it would be: `if (ready) two.Arm(3);`)
            var call = at.AncestorsAndSelf().TakeWhile(n => !(n is StatementSyntax)).OfType<InvocationExpressionSyntax>().FirstOrDefault(calledOn)
                ?? (at is StatementSyntax ? at.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>().FirstOrDefault(c => calledOn(c) && c.Parent is ExpressionStatementSyntax) : null);
            if (call == null || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || method.IsStatic || !IsIdentity(method.ContainingType))
                return false;
            var component = TypeHeld(local) as INamedTypeSymbol;
            if (component == null || !IsIdentity(component))
                component = method.ContainingType;
            string name = method.Name, made = local.Name;
            madeCalls.Add(method.OriginalDefinition);
            if (MethodSets(call, method, component, null, false, false, out var why) == null)
                RefuseAt(at, "PCS0524", $"`{made}` spawns at the end of the tick, and `{name}` {why}, so it can't be called yet. Set the fields here (`{made}.health = 50;`), and do the rest in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
            else
                RefuseAt(at, "PCS0524", $"`{made}` spawns at the end of the tick, so `{name}` can only be called right after the Spawn. {MadeCallOff(call, local)}");
            return true;
        }

        // Why a call of a method that only sets the new object's fields isn't among the lines right after its Spawn,
        // and what to write: its test asks something else (made on each side of it), a line before it is no such line
        // (moved down), or what it is handed calls code (worked out before).
        string MadeCallOff(InvocationExpressionSyntax call, ILocalSymbol local)
        {
            string made = local.Name;
            var line = call.FirstAncestorOrSelf<StatementSyntax>();
            StatementSyntax outer = line;
            IfStatementSyntax asked = null; // A test of the maker's that could say what it is made with
            var around = line?.Parent is BlockSyntax inBlock ? inBlock.Parent : line?.Parent;
            if (around is IfStatementSyntax test && (test.Statement == line || test.Statement == line.Parent))
            {
                outer = test;
                if (!(MadeTested(test.Condition) is ExpressionSyntax tested && Strip(tested) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local)))
                {
                    var spawn = LocalMaker(local);
                    bool namesMade(SyntaxNode node) => node.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(n => Same(model.GetSymbolInfo(n).Symbol, local));
                    if (MakerTestOff(test, spawn, namesMade) is string off)
                        return off;
                    asked = test;
                }
            }
            if (outer?.Parent is BlockSyntax block)
            {
                int i = block.Statements.IndexOf(outer);
                var before = i > 0 ? block.Statements[i - 1] : null;
                bool makes(StatementSyntax s) => s.Under<VariableDeclaratorSyntax>().Any(v => Same(model.GetDeclaredSymbol(v), local))
                    || s is ExpressionStatementSyntax kept && kept.Expression is AssignmentExpressionSyntax set && Strip(set.Left) is IdentifierNameSyntax left && Same(model.GetSymbolInfo(left).Symbol, local);
                // (the line before is one of those lines where they end at this one: SpawnSets from the line that makes it)
                int from = i - 1;
                while (from >= 0 && !makes(block.Statements[from]))
                    from--;
                bool taken = from >= 0 && from + SpawnSets(block.Statements, from, out _, out _, out _, out _, out _) == i;
                if (before != null && !makes(before) && !taken)
                    return $"Move this call above `{Brief(before)}`.";
            }
            if (asked != null)
                return "Put these calls and the object's field sets under one `if`, and any other line after it.";
            return "Its arguments can't call code or read the new object. Store them before the Spawn: `var to = ready ? rally : home;`";
        }

        InvocationExpressionSyntax LocalMaker(ILocalSymbol local) =>
            local.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<VariableDeclaratorSyntax>().Select(v => v.Initializer?.Value)
                .Where(v => v != null).Select(v => MakingCall(v, out _)).FirstOrDefault();

        // A refused value ends the whole run of sets. Point later sets back to it too, even when
        // the Edit groups several lines into one diagnostic. Only retrace the run on the error path.
        string MadeValueOff(SyntaxNode at, ILocalSymbol local)
        {
            var line = at.FirstAncestorOrSelf<StatementSyntax>();
            if (!(line?.Parent is BlockSyntax block) || !(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax()
                .FirstAncestorOrSelf<LocalDeclarationStatementSyntax>() is LocalDeclarationStatementSyntax declaration) || declaration.Parent != block)
                return null;
            bool fieldSet(StatementSyntax s, out AssignmentExpressionSyntax set)
            {
                set = (s as ExpressionStatementSyntax)?.Expression as AssignmentExpressionSyntax;
                return set != null && set.IsKind(SyntaxKind.SimpleAssignmentExpression) && Strip(set.Left) is MemberAccessExpressionSyntax target
                    && Strip(target.Expression) is IdentifierNameSyntax id && Same(model.GetSymbolInfo(id).Symbol, local)
                    && model.GetSymbolInfo(target).Symbol is IFieldSymbol;
            }
            int from = block.Statements.IndexOf(declaration), here = block.Statements.IndexOf(line);
            if (from < 0 || from >= here || !fieldSet(line, out _))
                return null;
            int first = from + SpawnSets(block.Statements, from, out var spawn, out _, out _, out _, out _);
            if (first > here || !fieldSet(block.Statements[first], out var stopped))
                return null;
            for (int i = first + 1; i < here; i++)
                if (!fieldSet(block.Statements[i], out _))
                    return null;
            string maker = (model.GetSymbolInfo(spawn).Symbol as IMethodSymbol)?.Name ?? "Spawn";
            if (Strip(stopped.Right) is MemberAccessExpressionSyntax read && Strip(read.Expression) is IdentifierNameSyntax receiver
                && Same(model.GetSymbolInfo(receiver).Symbol, local) && model.GetSymbolInfo(read).Symbol is IFieldSymbol { IsStatic: false } source
                && !Same(source, model.GetSymbolInfo(Strip(stopped.Left)).Symbol))
                return $"`{local.Name}` spawns at the end of the tick, so the assignment to `{Brief(stopped.Left)}` can't read `{Brief(read)}` yet. Store the initial value in a local before `{maker}`, then assign that local to both fields.";
            if (!CallsCode(stopped.Right) || stopped.Right.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>().Any(id => Same(model.GetSymbolInfo(id).Symbol, local)))
                return null;
            return $"`{Brief(stopped.Right)}` calls code, so `{Brief(stopped.Left)}` and the following fields can't be set as part of `{maker}`. Store the result in a local before `{maker}`, then assign that local to `{Brief(stopped.Left)}`.";
        }

        // Whether a reference is to an entity a Spawn of this method made: there is none until the tick ends.
        bool JustMade(Held held, SyntaxNode at)
        {
            // The object a making call gives, read or changed where it is made (`Instantiate(prefab).Fire();`,
            // `count = Spawn(new Enemy()).GetComponent<Enemy>().health;`)
            if (held.Variable == null && held.Entity != null && MakingCall(held.Entity, out _) is InvocationExpressionSyntax making)
            {
                string name = (making.Expression as SimpleNameSyntax ?? (making.Expression as MemberAccessExpressionSyntax)?.Name)?.Identifier.ValueText ?? "Spawn";
                RefuseAt(at, "PCS0524", $"What `{name}` makes spawns at the end of the tick. Set its fields right after (`var made = {name}(...); made.health = 50;`), and do the rest in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
                return true;
            }
            if (held.Variable != null)
                return false;
            if (Strip(held.Entity) is IdentifierNameSyntax id && model.GetSymbolInfo(id).Symbol is ILocalSymbol local && made.Contains(local))
            {
                if (MadeCallRefused(at, local))
                    return true;
                string after = LocalMaker(local) is InvocationExpressionSyntax maker && model.GetSymbolInfo(maker).Symbol?.Name == "Instantiate"
                    ? "`Instantiate`" : "the Spawn";
                RefuseAt(at, "PCS0524", MadeValueOff(at, local) ?? $"`{local.Name}` spawns at the end of the tick, so it can't be used here yet. Set its fields right after {after}, and do the rest in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
                return true;
            }
            // ...and through another name the new object was given before this line, with nothing set to it since:
            // a field (`fighter1 = f1; fighter1.Damaged += OnDamaged;`) or a local of one of its components
            // (`var viewer = miner.GetComponent<PurrChunkViewer>(); viewer.radius = r;`)
            if (MadeThrough(held.Entity, at, 0) is ILocalSymbol spawned)
            {
                string through = Strip(held.Entity).ToString();
                RefuseAt(at, "PCS0524", $"`{through}` is `{spawned.Name}`, which spawns at the end of the tick, so it can't be used here yet. Set its fields right after the Spawn (`{spawned.Name}.health = 50;`), and do the rest in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
                return true;
            }
            return false;
        }

        // The local a Spawn of this method made that `e` names at `at` through another name: a field or a local the
        // new object (or one of its components) was set to on a line before, with nothing else set to it between, or
        // a GetComponent of such a name. Null where it names none.
        ILocalSymbol MadeThrough(ExpressionSyntax e, SyntaxNode at, int depth)
        {
            e = Strip(e);
            if (e == null || depth > 4)
                return null;
            if (e is InvocationExpressionSyntax get && model.GetSymbolInfo(get).Symbol is IMethodSymbol asked && ApiOf(asked) == Api.GetComponent)
                return ReceiverOf(get) is ExpressionSyntax receiver && !(Strip(receiver) is ThisExpressionSyntax) ? MadeThrough(receiver, at, depth + 1) : null;
            bool own = e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax access && Strip(access.Expression) is ThisExpressionSyntax;
            if (!own || !(model.GetSymbolInfo(e).Symbol is ISymbol symbol))
                return null;
            if (symbol is ILocalSymbol local && made.Contains(local))
                return depth == 0 ? null : local;
            if (!(symbol is ILocalSymbol || symbol is IFieldSymbol field && !field.IsStatic || symbol is IPropertySymbol auto && !auto.IsStatic && IsAutoProperty(auto)))
                return null;
            // The last line before `at`, in the body it is in, that gives the name a value, where that line surely runs
            // before `at`: in a block `at` is in too. One that may not (under a test, in a loop of its own) leaves the
            // name naming what it named before, which may be no new object
            var body = at.AncestorsAndSelf().FirstOrDefault(n => n is BaseMethodDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax || n is AccessorDeclarationSyntax);
            if (body == null)
                return null;
            bool surely(SyntaxNode given)
            {
                var line = given.FirstAncestorOrSelf<StatementSyntax>();
                return line?.Parent is BlockSyntax block && at.Ancestors().Contains(block)
                    && given.Ancestors().TakeWhile(n => n != line).All(n => !(n is AnonymousFunctionExpressionSyntax));
            }
            ExpressionSyntax last = null;
            foreach (var node in body.DescendantNodes())
            {
                if (node.SpanStart >= at.SpanStart)
                    break;
                if (node.Span.End > at.SpanStart)
                    continue;
                if (node is VariableDeclaratorSyntax declarator && symbol is ILocalSymbol && Same(model.GetDeclaredSymbol(declarator), symbol))
                    last = surely(declarator) ? declarator.Initializer?.Value : null;
                else if (node is AssignmentExpressionSyntax set && (Strip(set.Left) is IdentifierNameSyntax || Strip(set.Left) is MemberAccessExpressionSyntax of && Strip(of.Expression) is ThisExpressionSyntax)
                         && Same(model.GetSymbolInfo(Strip(set.Left)).Symbol, symbol))
                    last = set.IsKind(SyntaxKind.SimpleAssignmentExpression) && surely(set) ? set.Right : null;
            }
            if (last == null)
                return null;
            return MadeThrough(last, at, depth + 1);
        }
    }
}
