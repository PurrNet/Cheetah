using System;

namespace PurrNet.Cheetah.Unity
{
    // What the editor's inspector reads and changes: the whole state the last frame showed, as a
    // packet of its own beside the frame's view packet, and a field of it changed, the match's through the machine that
    // runs it or for everyone in its Consensus room, this machine's own at once.
    public sealed unsafe partial class PurrRunner
    {
#if UNITY_EDITOR
        // Has every field of the simulated classes on the object of a PurrEntity hold what the frame shows of them, read
        // by plain C# or not: what the editor calls for the objects an Inspector shows (PurrIdentities.Inspect)
        internal static Action<PurrEntity> Inspected;

        // The simulated classes of a component, its own and those above it, with the schema's type of each and of its
        // [Local] fields (-1 for none): null for one that isn't simulated
        internal static Func<UnityEngine.Component, (Type type, int schema, int local)[]> InspectedClasses;

        // A value of a C# type the editor's assembly doesn't name, as one it does: a PlayerID as its place (uint), an
        // Entity as its PurrEntityId, a ScriptableObject as its row (int), null for one the game wasn't built with.
        // Any other as it is.
        internal static Func<Type, object, object> InspectedAs;
#endif

        // The project's prefab the game names `name` (UnityEngine.Prefabs.Enemies.Wolf, for Assets/Enemies/Wolf.prefab;
        // UnityEngine.Prefabs.Packages.com_studio_props.Crate, for a package's), null for none of the build's, or where
        // two would have the name
        internal UnityEngine.GameObject PrefabNamed(string name)
        {
            const string space = "UnityEngine.Prefabs.", assets = "Assets/", prefab = ".prefab";
            if (map == null || name == null || !name.StartsWith(space, StringComparison.Ordinal)) return null;
            var wanted = Letters(name.Substring(space.Length));
            string found = null;
            foreach (var asset in map.assets)
            {
                if (asset.scene || !asset.path.EndsWith(prefab, StringComparison.Ordinal)) continue;
                var from = asset.path.StartsWith(assets, StringComparison.Ordinal) ? assets.Length : 0;
                if (Letters(asset.path.Substring(from, asset.path.Length - from - prefab.Length)) != wanted) continue;
                if (found != null) return null;
                found = asset.guid;
            }
            return found != null ? PrefabOf(found) : null;
        }

        // A name's letters and digits alone: what a path and the game's name made of it both have
        static string Letters(string name)
        {
            var kept = new System.Text.StringBuilder(name.Length);
            foreach (var c in name)
            {
                if (char.IsLetterOrDigit(c)) kept.Append(c);
            }
            return kept.ToString();
        }

        PurrPacket inspected;
        int inspectedFrame = -1;

        // Every entity, component and singleton of the match and of this machine's local state, as the last frame showed
        // them: the tick itself (not blended toward the next), or the tick time travel shows. Read once a frame however
        // often it's asked; null outside a running game, or for a packet of another build.
        /// <summary>
        /// Every entity, component and singleton of the match and of this machine, as of the tick shown. Null when no
        /// game runs.
        /// </summary>
        public PurrPacket Inspect()
        {
            if (embed == IntPtr.Zero || schema == null) return null;
            var frame = UnityEngine.Time.frameCount;
            if (frame == inspectedFrame) return inspected;
            inspectedFrame = frame;
            inspected ??= new PurrPacket();
            uint size = 0;
            var bytes = library.Inspect(embed, &size);
            if (bytes == null || !inspected.Read(bytes, size) || inspected.SchemaHash != schema.Hash) return inspected = null;
            return inspected;
        }

        /// <summary>Makes the next <c>Inspect</c> read everything again, like after a change.</summary>
        public void InspectAgain()
        {
            inspectedFrame = -1;
        }

        // Changes the field at `offset` of the match's component `type` of `entity` (none for the singleton `type`): `value`
        // laid out as the inspected packet has it, its text and containers after it (PurrInspectWriter). The tick shown
        // while paused, else the latest, is written and the match goes on from it as ContinueFromHere goes on; a paused
        // match stays paused. In a Consensus room every machine has it after the same tick, a moment later, and Inspect
        // has it already. False while MatchFixed says why, or for bytes that aren't the field's.
        /// <summary>
        /// Changes a field of the match for every player, as an editor's Inspector does. False if it can't be changed.
        /// </summary>
        public bool SetMatchField(int type, uint offset, PurrEntityId entity, byte[] value)
        {
            if (embed == IntPtr.Zero || value == null || value.Length == 0) return false;
            bool done;
            fixed (byte* p = value) done = library.MatchField(embed, (uint)type, offset, entity.birth, entity.lineage, p, (uint)value.Length) != 0;
            fixed (PurrTravel* t = &travelNow) library.Travel(embed, t);
            InspectAgain();
            return done;
        }

        // Why the match's fields can't be changed from here now, "" where they can: the same string while it's the same
        internal string MatchFixed()
        {
            var why = embed != IntPtr.Zero && schema != null ? library.MatchFixed(embed) : null;
            return why != null ? matchFixedText.Of(why, 256) : "the game isn't running.";
        }

        StatusText matchFixedText;

        // ...and a field of this machine's local state, written at once: `type` the local fields' own type (a match
        // component's or singleton's local part, of `birth`/`lineage` or none), a local singleton's, or a component of
        // the local entity `birth`/`lineage`
        /// <summary>Changes a field of this machine's local state, right away. False if it can't be changed.</summary>
        public bool SetLocalField(int type, uint offset, ulong birth, ulong lineage, byte[] value)
        {
            if (embed == IntPtr.Zero || value == null || value.Length == 0) return false;
            bool done;
            fixed (byte* p = value) done = library.LocalField(embed, (uint)type, offset, birth, lineage, p, (uint)value.Length) != 0;
            InspectAgain();
            return done;
        }
    }
}
