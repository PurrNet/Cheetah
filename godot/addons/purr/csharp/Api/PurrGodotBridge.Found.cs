// Match.FindAll of a simulated class: what a walk of the scene tree finds, in its order, kept until a node enters, leaves
// or moves in the tree or the match gives or takes one. The extension says the order (_found_slots).
using System;
using System.Collections.Generic;
using Godot;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        static Node[] foundAll; // Every C# node that is alive, null where nothing is kept
        static Node foundIn;    // The scene they were found in
        static readonly Dictionary<Type, Array> FoundOf = new Dictionary<Type, Array>();

        internal static void LoseFound()
        {
            if (foundAll == null) return;
            foundAll = null;
            foundIn = null;
            FoundOf.Clear();
        }

        // Match.Scenes: what the runner lists for Simulated.scenes
        internal static List<PackedScene> Scenes<T>()
        {
            var scenes = new List<PackedScene>();
            var runner = Runner();
            if (runner == null) return scenes;
            using var said = runner.Call("_scenes_of", QualifiedName(typeof(T)));
            scenes.AddRange(said.AsGodotObjectArray<PackedScene>());
            return scenes;
        }

        // Null where the tree has to be walked: for a class or an interface that other nodes have too, say
        static T[] FoundIn<T>(Node scene)
        {
            if (!typeof(ISimulatedNode).IsAssignableFrom(typeof(T))) return null;
            if (!ReferenceEquals(foundIn, scene))
            {
                LoseFound();
                var runner = Runner();
                if (runner == null) return null;
                using var said = runner.Call("_find_csharp");
                if (!said.AsBool() || foundAll == null) return null;
                foundIn = scene;
            }
            if (FoundOf.TryGetValue(typeof(T), out var known)) return (T[])known;
            var found = new List<T>();
            foreach (var node in foundAll)
                if (node is T match) found.Add(match);
            var made = found.ToArray();
            FoundOf[typeof(T)] = made;
            return made;
        }

        internal sealed partial class Presentation
        {
            // (slot, component or -1 for the slot's own node) of each node the match has
            internal void Found(int[] slots)
            {
                LoseFound();
                var alive = new List<Node>(slots.Length / 2);
                for (int i = 0; i + 1 < slots.Length; i += 2)
                {
                    if ((uint)slots[i] >= (uint)Slots.Length) continue;
                    ref var entry = ref Slots[slots[i]];
                    int component = slots[i + 1];
                    var node = component < 0 ? entry.Node : entry.Comps != null && component < entry.Comps.Length ? entry.Comps[component] : null;
                    if (node is ISimulatedNode sim && sim.Alive) alive.Add(node);
                }
                foundAll = alive.ToArray();
            }
        }
    }
}
