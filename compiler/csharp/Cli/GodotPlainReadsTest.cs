extern alias godotapi;
extern alias godotstubs;

using System;
using System.Collections.Generic;
using System.Linq;
using GodotCollections = godotstubs::Godot.Collections;
using GodotNode = godotstubs::Godot.Node;
using StringName = godotstubs::Godot.StringName;
using Variant = godotstubs::Godot.Variant;
using godotapi::PurrNet.Cheetah;
using GApi = godotapi::PurrNet.Cheetah;

/// <summary>
/// What plain C# reads of an entity in Godot (PurrGodotBridge.Shown.cs): GetComponent, TryGetComponent and HasComponent of
/// a node and of an Entity, a class and a struct each, before a match, in one and after a component is taken off, and the
/// entity of a FindAll row.
/// </summary>
static class GodotPlainReadsTest
{
#pragma warning disable CS0649
    struct Clue : GApi.IComponent { public int Digit; }
    struct Named : GApi.IComponent { public string Text; public int Count; }
#pragma warning restore CS0649

    sealed class Guard : GApi.SimulatedIdentity { }
    sealed class Crate : GApi.SimulatedRigidBody3D { }
    sealed class Stunnable : GApi.SimulatedComponent { }
    sealed class Shield : GApi.SimulatedComponent { }

    // The runner's side of it (addons/purr/runtime/purr_runner.gd), which numbers the types
    sealed class Runner : GodotNode
    {
        public readonly Simulation Match = new Simulation();
        public int Asked;

        public override Variant Get(StringName property) => property.ToString() == "simulation" ? Match : default(Variant);

        public override Variant Call(StringName method, params Variant[] args)
        {
            if (method.ToString() != "_csharp_type") return default;
            Asked++;
            string name = args[1].AsString();
            int id = Match.Types.IndexOf(name);
            return new[] { id, args[2].AsString() != "" && args[2].AsString() != "class" ? 1 : 0 };
        }
    }

    // ...and the extension's (godot/extension/purr_godot.c), with the rows a frame shows
    sealed class Simulation : godotstubs::Godot.GodotObject
    {
        public long Frames = 1;
        public readonly List<string> Types = new List<string> { "Guard", "Stunnable", "Crate", "Shield", "Clue", "Named" };
        public readonly Dictionary<(long, string), Variant> Rows = new Dictionary<(long, string), Variant>();
        public readonly List<string> Asked = new List<string>();

        IEnumerable<KeyValuePair<(long, string), Variant>> Of(Variant type) => Rows.Where(r => r.Key.Item2 == Types[type.AsInt32()]).OrderBy(r => r.Key.Item1);

        public override Variant Call(StringName method, params Variant[] args)
        {
            Asked.Add(method.ToString());
            bool has = args.Length == 3 && Rows.ContainsKey((args[0].AsInt64(), Types[args[2].AsInt32()]));
            switch (method.ToString())
            {
                case "_shown_has": return has;
                case "_shown_bytes": return has ? Rows[(args[0].AsInt64(), Types[args[2].AsInt32()])] : new byte[0];
                case "_shown_fields": return has ? Rows[(args[0].AsInt64(), Types[args[2].AsInt32()])] : new GodotCollections.Dictionary();
                case "component_bytes": return Of(args[0]).SelectMany(r => r.Value.AsByteArray()).ToArray();
                case "_component_entities": return Of(args[0]).SelectMany(r => new[] { r.Key.Item1, 7L }).ToArray();
                case "_frames_shown": return Frames;
                default: return default;
            }
        }
    }

    public static List<string> Problems()
    {
        var problems = new List<string>();
        void Check(bool ok, string msg)
        {
            if (!ok) problems.Add("plain reads: " + msg);
        }

        var guard = new Guard { Name = "Guard" };
        var stun = new Stunnable { Name = "Stun" };
        var crate = new Crate { Name = "Crate" };
        var inner = new Shield { Name = "Shield" };
        guard.AddChild(stun);
        guard.AddChild(crate);
        crate.AddChild(inner);

        // Before the match has the node, as in _Ready: the scene's own classes, and no struct
        Check(guard.GetComponent<Stunnable>() == stun && guard.HasComponent<Stunnable>(), "a node's component of the scene before a match");
        Check(stun.GetComponent<Guard>() == guard, "the node a component is on, before a match");
        Check(!guard.TryGetComponent(out Shield none) && none == null, "another simulated node's component is its own");
        Check(!guard.HasComponent<Clue>() && guard.GetComponent<Clue>().Digit == 0 && !guard.TryGetComponent(out Clue _), "a struct before a match");
        Check(!default(GApi.Entity).HasComponent<Guard>() && !default(GApi.Entity).HasComponent<Clue>(), "no entity has no component");

        var tree = new godotstubs::Godot.SceneTree();
        var runner = new Runner { Name = "Purr" };
        tree.Root.AddChild(runner);
        var previous = godotstubs::Godot.Engine.StandInMainLoop;
        godotstubs::Godot.Engine.StandInMainLoop = tree;
        try
        {
            var shown = new GApi.PurrGlobals();
            shown.RegisterSlot(2, guard, 102, 7, null, new GodotCollections.Array { stun });
            shown.RegisterSlot(3, crate, 103, 7, null, new GodotCollections.Array { inner });
            guard._PurrSetEntity(102, 7, true, 1, false);
            stun._PurrSetEntity(102, 7, true, 1, false);
            crate._PurrSetEntity(103, 7, true, 1, false);
            var name = new GodotCollections.Dictionary { ["Text"] = "Ann", ["Count"] = 3 };
            foreach (var row in new (long, string, Variant)[] { (102, "Guard", true), (102, "Stunnable", true), (103, "Crate", true), (103, "Shield", true),
                (102, "Clue", BitConverter.GetBytes(41)), (103, "Clue", BitConverter.GetBytes(42)), (103, "Named", name) })
                runner.Match.Rows[(row.Item1, row.Item2)] = row.Item3;

            // A class, on a node and on an Entity
            var entity = guard.Entity;
            Check(entity.GetComponent<Guard>() == guard && entity.GetComponent<Stunnable>() == stun, "an entity's node and its component");
            Check(entity.TryGetComponent(out Stunnable found) && found == stun && entity.HasComponent<Stunnable>(), "TryGetComponent and HasComponent of a class");
            Check(stun.GetComponent<Guard>() == guard && guard.GetComponent<Stunnable>() == stun, "a node's own class and its component's");
            Check(!entity.HasComponent<Crate>() && entity.GetComponent<Shield>() == null, "a class the entity hasn't");

            // A struct: its bytes, or its fields by name where C# lays it out in no such way
            Check(guard.GetComponent<Clue>().Digit == 41 && entity.GetComponent<Clue>().Digit == 41, "a struct's value");
            Check(crate.TryGetComponent(out Clue clue) && clue.Digit == 42 && crate.HasComponent<Clue>(), "TryGetComponent and HasComponent of a struct");
            Check(crate.TryGetComponent(out Named named) && named.Text == "Ann" && named.Count == 3, "a struct with text");
            Check(!guard.TryGetComponent(out named) && named.Text == null && !guard.HasComponent<Named>(), "a struct the entity hasn't");

            // Whose row FindAll gave
            var clues = GApi.Match.FindAll<Clue>();
            Check(clues.Count == 2 && clues[1].Digit == 42 && clues.Entity(1) == crate.Entity && clues.Entity(0) == guard.Entity, "the entity of a FindAll row");
            Check(runner.Match.Asked.Count(asked => asked == "_component_entities") == 1, "a frame's row entities are asked for once");
            runner.Match.Frames++;
            Check(Thrown(() => clues.Entity(0)) is InvalidOperationException late && late.Message.Contains("FindAll<Clue>().Entity(0) was called in a later frame"),
                "rows of a frame that is past have to say so");
            Check(Thrown(() => clues.Entity(2)) is ArgumentOutOfRangeException, "a row there isn't");

            // The match took the component off, whose node stays in the scene
            runner.Match.Rows.Remove((102, "Stunnable"));
            runner.Match.Rows.Remove((102, "Clue"));
            Check(guard.GetComponent<Stunnable>() == null && !guard.HasComponent<Stunnable>(), "a class the match took off");
            Check(!guard.HasComponent<Clue>() && guard.GetComponent<Clue>().Digit == 0, "a struct the match took off");

            // Another build numbers its types anew, which the runner says
            int asked = runner.Asked;
            Check(crate.GetComponent<Clue>().Digit == 42 && runner.Asked == asked, "a type's number is asked for once");
            runner.Match.Types.Reverse();
            GApi.PurrGlobals.LoseTypes();
            Check(crate.GetComponent<Clue>().Digit == 42 && crate.HasComponent<Shield>() && runner.Asked == asked + 2, "a type's number in another build");

            // The entity left the frame
            shown.UnregisterSlot(2);
            shown.ClearLeaving();
            Check(entity.GetComponent<Guard>() == null && !entity.HasComponent<Guard>(), "an entity no longer shown");
        }
        finally
        {
            godotstubs::Godot.Engine.StandInMainLoop = previous;
            GApi.PurrGlobals.LoseTypes();
        }
        return problems;
    }

    static Exception Thrown(Func<object> call)
    {
        try { call(); return null; }
        catch (Exception e) { return e; }
    }
}
