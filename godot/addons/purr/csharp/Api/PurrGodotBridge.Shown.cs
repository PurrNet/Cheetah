// What plain C# reads of one entity: GetComponent<T>(), TryGetComponent and HasComponent of a simulated node and of an
// Entity. A class is the node that shows the entity, or a SimulatedComponent of it. A struct is its value as this frame
// shows it, which the game sends from the first question about its type on. No match, no entity and an entity without
// the component are all none: null, the default and false, as in Unity.
using System;
using System.Collections.Generic;
using Godot;

namespace PurrNet.Cheetah
{
    internal static partial class PurrGodotBridge
    {
        // The runner's names and the extension's for what a read asks, made once
        static class Asks
        {
            internal static readonly StringName Type = "_csharp_type", Match = "simulation", Has = "_shown_has", Bytes = "component_bytes",
                Entities = "_component_entities", Frames = "_frames_shown", ShownBytes = "_shown_bytes", ShownFields = "_shown_fields",
                Families = "_csharp_families";
        }

        // A component's number in the match's schema, by which a read asks the extension itself, with no call into
        // GDScript and no name. The runner is asked for it once a match and build
        struct Numbered
        {
            internal int Of;       // The `types` it was asked under
            internal int Id;       // -1 for a component the match hasn't
            internal bool Alike;   // C# lays it out as the match does
        }

        static int types = 1;      // Counted up as the runner's match or its build becomes another
        static GodotObject match;  // The extension's PurrSimulation

        internal static void LoseTypes()
        {
            types++;
            LoseResources();
            match = null;
            Families.Clear();
        }

        // Whether the match has the component: false before there is one, which isn't kept
        static bool Ask(ref Numbered type, string qualified, string simple, string layout, out GodotObject shown)
        {
            if (type.Of != types)
            {
                shown = null;
                var runner = Runner();
                if (runner == null) return false;
                using var said = runner.Call(Asks.Type, qualified, simple, layout);
                var numbers = said.AsInt32Array();
                if (numbers == null || numbers.Length < 2) return false;
                using var simulation = runner.Get(Asks.Match);
                match = simulation.AsGodotObject();
                type = new Numbered { Of = types, Id = numbers[0], Alike = numbers[1] != 0 };
            }
            shown = match;
            return type.Id >= 0;
        }

        static class Struct<T>
        {
            internal static Numbered Type;
            internal static bool Ask(out GodotObject shown) =>
                PurrGodotBridge.Ask(ref Type, Component<T>.Name, typeof(T).Name, Component<T>.Layout ?? "", out shown);
        }

        static readonly Dictionary<Type, Numbered> ClassTypes = new Dictionary<Type, Numbered>();

        internal static bool Has<T>(ISimulatedNode node) => typeof(T).IsValueType ? node.Alive && HasRow<T>(node.Entity) : TryGet<T>(node, out _);

        internal static bool Has<T>(Entity entity) => typeof(T).IsValueType ? HasRow<T>(entity) : TryGet<T>(entity, out _);

        internal static bool TryGet<T>(ISimulatedNode node, out T component)
        {
            component = default;
            if (node.Alive) return TryGet(node.Entity, out component);
            // Before the match has the node (_Ready), its classes are the scene's
            return !typeof(T).IsValueType && Beside((Node)node, out component);
        }

        internal static bool TryGet<T>(Entity entity, out T component)
        {
            component = default;
            if (entity == default) return false;
            if (typeof(T).IsValueType) return Read(entity, ref component);
            if (Presentation.Shown?.ClassOf(entity, typeof(T)) is not T found) return false;
            // A SimulatedComponent whose component the match took off stays in the scene
            var type = found.GetType();
            ClassTypes.TryGetValue(type, out var numbered);
            string name = QualifiedName(type);
            bool kept = Ask(ref numbered, name, ShortName(name), "class", out var shown);
            ClassTypes[type] = numbered;
            // One the match keeps nothing of has no component to lose
            if (shown == null || kept && !shown.Call(Asks.Has, unchecked((long)entity.birth), unchecked((long)entity.lineage), numbered.Id).AsBool()) return false;
            component = found;
            return true;
        }

        // What the match has a class or a struct as: a .purr component's node by the component's own name
        static string QualifiedName(Type type) =>
            ((PurrNodeAttribute)Attribute.GetCustomAttribute(type, typeof(PurrNodeAttribute), false))?.Component ?? (type.FullName ?? type.Name).Replace('+', '.');

        static string ShortName(string qualified) => qualified.Substring(qualified.LastIndexOf('.') + 1);

        // What a field of type `type` holds of the entity that `node` shows: the node, or the SimulatedComponent under it
        static GodotObject Shows(GodotObject node, Type type) =>
            node == null || type.IsInstanceOfType(node) ? node : node is Node over ? Under(over, type) : null;

        static bool Beside<T>(Node node, out T found)
        {
            while (node is SimulatedComponent && node.GetParent() is Node up) node = up;
            if (Shows(node, typeof(T)) is T here) { found = here; return true; }
            found = default;
            return false;
        }

        static Node Under(Node node, Type type)
        {
            for (int i = 0, count = node.GetChildCount(); i < count; i++)
            {
                var child = node.GetChild(i);
                if (child is SimulatedComponent && type.IsInstanceOfType(child)) return child;
                // Another simulated node's components are its own entity's
                if ((child is not ISimulatedNode || child is SimulatedComponent) && Under(child, type) is Node found) return found;
            }
            return null;
        }

        static bool HasRow<T>(Entity entity) => entity != default && Struct<T>.Ask(out var shown)
            && shown.Call(Asks.Has, unchecked((long)entity.birth), unchecked((long)entity.lineage), Struct<T>.Type.Id).AsBool();

        // A struct component's value of one entity. Numbers and vectors laid out as the match has them come as their
        // bytes. Any other field (text, a player, an entity, a list) comes by its name.
        static bool Read<T>(Entity entity, ref T value)
        {
            if (!Struct<T>.Ask(out var shown)) return false;
            long birth = unchecked((long)entity.birth), lineage = unchecked((long)entity.lineage);
            int id = Struct<T>.Type.Id;
            if (Struct<T>.Type.Alike)
            {
                using var row = shown.Call(Asks.ShownBytes, birth, lineage, id);
                var bytes = row.AsByteArray();
                if (bytes.Length == 0) return false;
                value = Component<T>.Cast(bytes)[0];
                return true;
            }
            if (!shown.Call(Asks.Has, birth, lineage, id).AsBool()) return false;
            using var said = shown.Call(Asks.ShownFields, birth, lineage, id);
            using var fields = said.AsGodotDictionary();
            value = (T)HydrateStruct(typeof(T), fields, Presentation.Shown);
            return true;
        }

        // The node of a packet's entity that is a `type`, null for none, and the entity a node shows: none for a node that
        // isn't in the match
        internal static Node NodeShowing(Entity entity, Type type) => Presentation.Shown?.ClassOf(entity, type)
            ?? (Presentation.Shown?.Resolve(entity.birth, entity.lineage) is var node && type.IsInstanceOfType(node) ? node : null);

        internal static Entity EntityShown(Node node)
        {
            if (node is ISimulatedNode simulated) return simulated.Alive ? simulated.Entity : default;
            using var its = node.Get("entity");
            return its.AsGodotDictionary() is { Count: > 0 } entity
                ? new Entity(unchecked((ulong)entity["birth"].AsInt64()), unchecked((ulong)entity["lineage"].AsInt64())) : default;
        }

        internal sealed partial class Presentation
        {
            // The node of an entity's that is a `type`: the one that shows it, or a SimulatedComponent of it
            internal Node ClassOf(Entity entity, Type type)
            {
                if (!SlotOf.TryGetValue((entity.birth, entity.lineage), out int slot)) return null;
                ref var entry = ref Slots[slot];
                if (type.IsInstanceOfType(entry.Node) && GodotObject.IsInstanceValid(entry.Node)) return entry.Node;
                if (entry.Comps == null) return null;
                foreach (var component in entry.Comps)
                    if (type.IsInstanceOfType(component) && GodotObject.IsInstanceValid(component)) return component;
                return null;
            }
        }
    }
}
