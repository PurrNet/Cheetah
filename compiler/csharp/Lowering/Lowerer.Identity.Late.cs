// Tick ordering: every `[Simulate]` method is a `[Tick]`, which purrc orders against the physics
// and the animators' steps by what it does. Written here is what the developer says besides:
//  - `[Simulate, Before(Stages.Tick)]` / `[Simulate, After(Stages.Tick)]`: `[Tick(First)]` / `[Tick(Last)]`;
//  - `[Simulate] void LateUpdate()` (legacy Unity name): after every FixedUpdate, Update and OnTick;
//  - `[Simulate, Before(Stages.Physics)]` / `[Simulate, After(Stages.Physics)]`: runs before/after the physics step;
//  - `[Simulate, Before<Player>]` / `[Simulate, After<Player>]`: runs before/after `Player`'s `[Simulate]` methods.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool HasStageOrder(IMethodSymbol method, string direction, int stage) =>
            Attributes(method, direction).Any(a => a.AttributeClass.Arity == 0 && a.ConstructorArguments.Length == 1
                && IsPurr(a.ConstructorArguments[0].Type, "Stages") && a.ConstructorArguments[0].Value is int v && v == stage);

        // What an order that names `method` waits for, by its names in Purr where `from` is: the method, once a class
        // region it runs in, and each override of it, which runs in its place for the classes under it. Never `from` itself
        List<string> RunsOf(IMethodSymbol method, ISymbol from)
        {
            method = method.OriginalDefinition;
            var runs = new List<IMethodSymbol> { method };
            if (Inherits && Overridable(method) && IsIdentity(method.ContainingType))
                runs.AddRange(Overriders(method, method.ContainingType).Select(c => Declared(c, Slot(method))));
            var names = new List<string>();
            foreach (var m in runs)
            {
                if (m.IsAbstract || Same(m, from.OriginalDefinition))
                    continue;
                string space = SpaceOf(m), of = space.Length == 0 || space == SpaceOf(from) ? "" : space + ".";
                names.AddRange((Regions(m) is List<ClassRegion> regions ? regions.Select(r => ViewNameFor(m, r.Root)) : new[] { PurrName(m) }).Select(n => of + n));
            }
            return names.Distinct().ToList();
        }

        // `[Simulate]` methods of one specific `SimulatedIdentity` class `target`, which `from` is ordered against
        List<string> ClassSimulateTargets(INamedTypeSymbol target, IMethodSymbol from)
        {
            var names = new List<string>();
            if (identitiesRefused.Contains(target))
                return names;
            foreach (var m in target.GetMembers().OfType<IMethodSymbol>())
            {
                if (m.IsStatic || !Has(m, "Simulate") || Entries.Count(k => Has(m, k)) != 1)
                    continue;
                names.AddRange(RunsOf(m, from));
            }
            return names.Distinct().ToList();
        }

        string PhysicsStageTargets()
        {
            if (inProject)
                return PhysicsSteps();
            // ...a folder's game by the packages its C# has; a Godot game's by its bodies (GodotPrescan), whose packages
            // the addon gives purrc and not the C# compile: by the packages alone `[After(Stages.Physics)]` said nothing
            var parts = new List<string>();
            if (IsGodotHost ? godotHas3D : HasPackage("Box3D"))
                parts.Add("Box3D.PhysicsStages.Step");
            if (IsGodotHost ? godotHas2D : HasPackage("Box2D"))
                parts.Add("Box2D.PhysicsStages.Step");
            return parts.Count > 0 ? string.Join(", ", parts) : null;
        }

        // `[Tick]`: a [Simulate] method, and with `[Before(Stages.Tick)]` or `[After(Stages.Tick)]` the first or the last
        // of them. Which side of the physics and the animators' steps it is on, by what it changes and asks, is purrc's to
        // say, for every engine (compiler/src/tick_order.inc). One that sets an object's layer names the
        // physics steps, whose colliders take it: purrc sees the UnityEngine.Layer it writes alone.
        void TickLine(MethodDeclarationSyntax syntax, IMethodSymbol method)
        {
            bool first = HasStageOrder(method, "Before", 0), last = HasStageOrder(method, "After", 0);
            if (first && last)
                Report(syntax.Identifier, "PCS1136", $"`{method.Name}` can't run both before and after every other [Simulate] method. Remove [Before(Stages.Tick)] or [After(Stages.Tick)].");
            var said = new List<string>();
            if (first || last)
                said.Add(first ? "First" : "Last");
            if (code != null && code.LayerSet && PhysicsStageTargets() is string physics)
                said.Add(physics);
            Line(0, said.Count > 0 ? "[Tick(" + string.Join(", ", said) + ")]" : "[Tick]");
        }

        void TickOrder(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind)
        {
            string here = SpaceOf(method);
            bool lateUpdate = kind == "system" && !method.IsStatic && method.Name == "LateUpdate" && IsIdentity(method.ContainingType);
            bool velocity = kind == "system" && HearsVelocity(method); // (its place in the tick is its own: Unity.Agents)
            if (velocity)
                VelocityOrder();
            else if (kind == "system")
                TickLine(syntax, method);

            foreach (var dir in new[] { "Before", "After" })
            {
                foreach (var a in Attributes(method, dir))
                {
                    // A view's of other views is the passes' and PassedAttributes' (Identity.Passes)
                    if (kind == "view" && ViewOrder(method, a) != null)
                        continue;
                    // `[Before<Player>]` / `[After<Player>]`
                    if (a.AttributeClass.Arity == 1 && a.AttributeClass.TypeArguments[0] is INamedTypeSymbol target)
                    {
                        if (kind != "system")
                        {
                            Report(syntax.Identifier, "PCS0519", $"`[{dir}<{target.Name}>]` only works on [Simulate] methods, and `{method.Name}` is {Attributed(kind)}. Remove it.");
                            continue;
                        }
                        if (Same(target, method.ContainingType))
                        {
                            Report(syntax.Identifier, "PCS0519", $"`[{dir}<{target.Name}>]` can't order `{target.Name}` against itself. Name the method: `[{dir}(nameof(OtherMethod))]`.");
                            continue;
                        }
                        var targets = ClassSimulateTargets(target, method);
                        if (targets.Count == 0)
                        {
                            Report(syntax.Identifier, "PCS0519", $"`[{dir}<{target.Name}>]` has no effect, because `{target.Name}` has no [Simulate] methods. Remove it.");
                            continue;
                        }
                        Line(0, "[" + dir + "(" + string.Join(", ", targets) + ")]");
                        continue;
                    }
                    // `[Before(Stages.Tick)]`, `[After(Stages.Physics)]`, `[After(Stages.Animation)]`...
                    if (a.AttributeClass.Arity == 0 && a.ConstructorArguments.Length == 1 && IsPurr(a.ConstructorArguments[0].Type, "Stages") && a.ConstructorArguments[0].Value is int stage)
                    {
                        if (kind != "system" || velocity)
                        {
                            string stageName = stage == 0 ? "Stages.Tick" : stage == 1 ? "Stages.Physics" : "Stages.Animation";
                            Report(syntax.Identifier, "PCS0519", $"`[{dir}({stageName})]` only works on [Simulate] methods, and `{method.Name}` is {Attributed(velocity ? "event" : kind)}. Remove it.");
                            continue;
                        }
                        if (stage == 1 && PhysicsStageTargets() is string physics) // (Stages.Tick is [Tick]'s, TickLine)
                            Line(0, "[" + dir + "(" + physics + ")]");
                        // Where the build has the animator: a name outside the #if would bring it into every game
                        // (compiler/lsp/packages.c, names_in), and with none there's nothing to be on a side of
                        if (stage == 2)
                        {
                            Line(0, "#if PACKAGE_ANIMATOR");
                            Line(0, "[" + dir + "(Animator.AnimatorStages.Step)]");
                            Line(0, "#endif");
                        }
                    }
                }
            }

            if (lateUpdate && !HasStageOrder(method, "After", 0))
            {
                var names = new List<string>();
                foreach (var type in IdentityTypes())
                {
                    if (identitiesRefused.Contains(type))
                        continue;
                    foreach (var message in new[] { "FixedUpdate", "Update", "OnTick" })
                        foreach (var m in type.GetMembers(message).OfType<IMethodSymbol>())
                        {
                            if (m.IsStatic || m.IsAbstract || !Has(m, "Simulate") || Entries.Count(k => Has(m, k)) != 1)
                                continue;
                            string space = SpaceOf(m);
                            string of = space.Length == 0 || space == here ? "" : space + ".";
                            names.AddRange((Regions(m) is List<ClassRegion> regions ? regions.Select(r => ViewNameFor(m, r.Root)) : new[] { PurrName(m) }).Select(n => of + n));
                        }
                }
                names = names.Distinct().ToList();
                if (names.Count > 0)
                    Line(0, "[After(" + string.Join(", ", names) + ")]");
            }
        }
    }
}
