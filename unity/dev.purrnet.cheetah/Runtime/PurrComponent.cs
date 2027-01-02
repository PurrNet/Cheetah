using System;
using System.Collections.Generic;
using System.Text;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // A Purr component on a GameObject. The package generates one for each of the game's components, into
    // Packages/dev.purrnet.cheetah.generated, its fields the component's. Outside Play they're what's authored, which purr bakes into
    // the game's prefabs and scenes. In Play they're the entity's own values this frame, as Purr's views see them,
    // written before scripts' Update: a script reads them as fields, its local fields too. Writing one changes nothing
    // in the match, which is the server's: send a command. What a script wrote stands until the match changes that
    // entity's component, as a place it sets does.
    //
    // The runner reads a component from the match once one of it is enabled on a GameObject, or a script asked
    // (PurrRunner.Read, a PurrEntity's Has, TryGet and Get): what nothing in Unity reads stays out of the game's
    // frame. While it's read, every shown entity that has it has its component, as authored or added by the runner.
    // Disabling one doesn't take the component from its entity: it says this GameObject doesn't read it, and while
    // the only ones there are disabled ones, the component isn't read.
    [RequireComponent(typeof(PurrEntity))]
    [Icon(PurrIcon.Component)]
    public abstract class PurrComponent : MonoBehaviour
    {
        // Its Purr component's name, as the schema has it: "Combat.Health"
        public abstract string PurrName { get; }

        // The entity's value this frame: `values` its bytes in the frame's view packet, laid out as the schema says, and
        // `locals` its local fields' (null for a component with none)
        protected internal abstract unsafe void ReadLive(byte* values, byte* locals, PurrPacket packet, PurrRunner runner);

        // What its fields hold of Unity's own, handed to Purr (PurrAssets): generated for a component with a local
        // field that holds one of Unity's objects, which is set in Unity's inspector, or by a script. Each frame its
        // entity is shown, after ReadLive.
        protected internal virtual void WriteAssets(PurrAssets assets)
        {
        }

        internal int LiveFrame = -1; // The runner's frame that last showed it: one the entity lost isn't
        // The runner's pass that last had it, and its row and its local fields' row there, which it was last written from
        // (PurrRunner.LiveOf): 0 for one just made, or on an object that starts showing another entity
        [NonSerialized] internal int LiveRun, LiveRow, LiveLocalRow;
        internal int AssetsRun = -1; // The runner's game its assets were handed to (PurrRunner.Live)...
        internal PurrEntityId AssetsOf; // ...and for which entity
        internal bool AssetsLocal;      // ...of which world
        internal bool Woken;         // Unity woke it, so it says when it is destroyed (Destroyed)
        internal PurrEntity Beside;  // The PurrEntity that keeps it among its GameObject's Purr components, once it does

        // What plain C# subscribed to of what is sent to its entity (PurrEvents.Subscribe, in the API's assembly): null
        // for nothing. It ends as this is destroyed
        [NonSerialized] internal object Subscribed;
        internal static Action<object> Unsubscribe;

        // A command its entity takes, as the generated class has each (`target.Heal(20)`): to the running match, as
        // PurrRunner.SendCommand
        protected void PurrSend(string command, params object[] values)
        {
            PurrRunner.SendFrom(this, command, values);
        }

        // What GameObjects say of each generated component, counted as Unity wakes, enables, disables and destroys
        // them: how many are enabled on active GameObjects, how many are disabled themselves (their own checkbox, not
        // their GameObject's), and whether one was ever enabled. A component is read once one was enabled, and from
        // then on, GameObjects of it coming and going or not, unless the only ones there are disabled ones.
        sealed class Said
        {
            public int on, off;
            public bool had;

            public bool Read => on > 0 || (had && off == 0);
        }

        static readonly Dictionary<Type, Said> saidOf = new Dictionary<Type, Said>();
        Said said;
        bool switchedOff; // Counted among its type's disabled ones

        // Moves as whether a type is read does
        internal static int EnabledVersion { get; private set; }

        // Moves as one Unity woke is destroyed: while it stays, those a runner keeps by their rows are there
        internal static int Destroyed { get; private set; }

        // Whether GameObjects read generated component `kind`
        internal static bool AnyEnabled(Type kind)
        {
            return saidOf.TryGetValue(kind, out var said) && said.Read;
        }

        Said Mine()
        {
            if (said != null) return said;
            var kind = GetType();
            if (!saidOf.TryGetValue(kind, out said)) saidOf[kind] = said = new Said();
            return said;
        }

        // One disabled from the start, as a prefab can have it, is woken but never enabled
        protected virtual void Awake()
        {
            Woken = true;
            if (enabled) return;
            var counts = Mine();
            var read = counts.Read;
            switchedOff = true;
            counts.off++;
            if (counts.Read != read) EnabledVersion++;
        }

        protected virtual void OnEnable()
        {
            var counts = Mine();
            var read = counts.Read;
            counts.on++;
            counts.had = true;
            if (switchedOff)
            {
                switchedOff = false;
                counts.off--;
            }
            if (counts.Read != read) EnabledVersion++;
        }

        protected virtual void OnDisable()
        {
            var counts = Mine();
            var read = counts.Read;
            if (counts.on > 0) counts.on--;
            if (!enabled && !switchedOff) // Its own checkbox: a GameObject going, or put away, leaves it set
            {
                switchedOff = true;
                counts.off++;
            }
            if (counts.Read != read) EnabledVersion++;
        }

        protected virtual void OnDestroy()
        {
            Destroyed++;
            if (Subscribed != null) Unsubscribe?.Invoke(this);
            if (!switchedOff) return;
            var counts = Mine();
            var read = counts.Read;
            switchedOff = false;
            counts.off--;
            if (counts.Read != read) EnabledVersion++;
        }

#if UNITY_EDITOR
        // What is typed over a field in the Inspector in Play is the match's again in the next frame: the match doesn't
        // take it, and the Inspector isn't to show what it hasn't
        protected virtual void OnValidate()
        {
            LiveRun = 0;
            if (!ReferenceEquals(Beside, null) && !ReferenceEquals(Beside.runner, null)) Beside.runner.LiveChanged();
        }
#endif

        // A runner starting (a new match's) reads what GameObjects have enabled now: what the last one's had, and has
        // no more, isn't read for that
        internal static void StartOver()
        {
            foreach (var counts in saidOf.Values) counts.had = counts.on > 0;
            EnabledVersion++;
        }

        // Play entered without a domain reload starts counting again
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ForgetEnabled()
        {
            saidOf.Clear();
            EnabledVersion++;
        }
    }

    // A component that makes its entity a part of another's body (its package's unity.json, "part"): purr writes it on
    // the generated component, so where a part's shapes are is found with no look through the GameObject's fields.
    public interface IPurrPart
    {
        // The GameObject of the body it's a part of, or null
        GameObject PurrPartOf { get; }
    }

    // Unity's assets on their way into the game's local state: what a generated component's or singleton's
    // WriteAssets hands over, a field at a time. Local fields alone take them, as the match holds nothing of
    // Unity's, so nothing here reaches the match, a hash or another machine.
    public sealed class PurrAssets
    {
        readonly PurrRunner runner;
        internal int Type;           // The schema's type of the local fields written
        internal PurrEntityId Entity; // Whose they are: none for a singleton's
        internal bool All;           // The entity, or the game, is another than last time: every field is handed again

        internal PurrAssets(PurrRunner runner)
        {
            this.runner = runner;
        }

        // The field at `offset` of the local fields that's one of Unity's own objects to Purr (a UnityEngine.Material
        // or AudioClip field). Purr is handed `item` when it's another than `given`, the one handed last, which the
        // caller keeps. A field left with none stays as Purr has it, and one whose object is taken away is left with
        // none. Purr reads nothing of it, and gives it back where the field is read.
        public void Object(uint offset, UnityEngine.Object item, ref UnityEngine.Object given)
        {
            if (All) given = null;
            if (item == null)
            {
                if (!ReferenceEquals(given, null)) runner.GiveObject(Type, offset, Entity, null);
                given = null;
                return;
            }
            if (ReferenceEquals(item, given)) return;
            runner.GiveObject(Type, offset, Entity, item);
            given = item;
        }
    }

    // The Inspector's icons of Purr's scripts (dev.purrnet.cheetah's Editor/Icons): the generated components name Component
    public static class PurrIcon
    {
        const string Folder = "Packages/dev.purrnet.cheetah/Editor/Icons/";
        public const string Component = Folder + "PurrComponent.png";
        public const string Entity = Folder + "PurrEntity.png";
        public const string Purr = Folder + "PurrFile.png";
    }

    // One of the match's singletons, as the package generates it: its fields this frame, its local fields too, as Purr's
    // views see them. PurrRunner.Get<T>() gives the one the runner keeps.
    public abstract class PurrSingleton
    {
        public abstract string PurrName { get; }

        protected internal abstract unsafe void ReadLive(byte* values, byte* locals, PurrPacket packet, PurrRunner runner);

        // As a component's: what a local field holds of Unity's, which a script sets (a singleton has no inspector)
        protected internal virtual void WriteAssets(PurrAssets assets)
        {
        }

        internal int AssetsRun = -1;
    }

    // One of the match's events, as this machine's local handlers hear it (PurrRunner.On, OnVerified, and an entity's
    // PurrEntity.On): its fields, and what it was sent to.
    public abstract class PurrEvent
    {
        public abstract string PurrName { get; }

        // The tick that sent it
        public uint Tick { get; internal set; }

        // Heard once the server confirmed its tick, as `local event(verified Hit hit)` hears it; else as predicted,
        // which a correction can turn out not to have happened
        public bool Verified { get; internal set; }

        // The entity it was sent to: its GameObject this frame (null for the world, or an entity that isn't shown),
        // and its handle
        public GameObject Target { get; internal set; }
        public PurrEntityId TargetEntity { get; internal set; }

        protected internal abstract unsafe void ReadLive(byte* values, PurrPacket packet, PurrRunner runner);
    }

    // One of the game's commands, as the package generates it: PurrRunner.Send sends it, as local code's Send does.
    public abstract class PurrCommand
    {
        public abstract string PurrName { get; }

        // Its value, with its text and lists, into `writer`
        protected internal abstract void Pack(PurrCommandWriter writer);
    }

    // A command's bytes as purr_embed_command takes them: its value, then its text and lists, a count, each one's
    // {offset, length}, then their bytes. The runner keeps one, so a command sent every frame makes nothing new.
    public sealed unsafe class PurrCommandWriter
    {
        readonly PurrRunner runner;
        byte[] value = new byte[64];
        int valueSize;
        byte[] held = new byte[256]; // The text and lists' bytes, one after another
        int heldSize;
        int[] entries = new int[8];  // Each one's offset and length in `held`
        int entryCount;
        byte[] packed = new byte[256];

        internal PurrCommandWriter(PurrRunner runner)
        {
            this.runner = runner;
        }

        internal void Reset()
        {
            valueSize = heldSize = entryCount = 0;
        }

        // `size` more bytes of `held`, as an entry: where they start.
        int Entry(int size)
        {
            var end = checked(heldSize + size);
            if (held.Length < end) Array.Resize(ref held, Math.Max(end, held.Length * 2));
            if (entries.Length < (entryCount + 1) * 2) Array.Resize(ref entries, entries.Length * 2);
            entries[entryCount * 2] = heldSize;
            entries[entryCount * 2 + 1] = size;
            entryCount++;
            heldSize += size;
            return heldSize - size;
        }

        // Woven commands write directly into the entry.
        internal byte[] CommandItems(int bytes, out int start, out int handle)
        {
            start = Entry(bytes);
            handle = entryCount;
            return held;
        }

        public PurrText Text(string text)
        {
            if (string.IsNullOrEmpty(text)) return default;
            var size = Encoding.UTF8.GetByteCount(text);
            var at = Entry(size);
            Encoding.UTF8.GetBytes(text, 0, text.Length, held, at);
            return new PurrText { handle = (uint)entryCount };
        }

        public PurrList List<T>(List<T> items) where T : unmanaged
        {
            if (items == null || items.Count == 0) return default;
            var at = Entry(items.Count * sizeof(T));
            fixed (byte* to = &held[at])
            {
                for (var i = 0; i < items.Count; i++) ((T*)to)[i] = items[i];
            }
            return new PurrList { handle = (uint)entryCount };
        }

        // ...of players, each by its place in the match
        public PurrList Players(List<PlayerID> items)
        {
            if (items == null || items.Count == 0) return default;
            var at = Entry(items.Count * sizeof(uint));
            fixed (byte* to = &held[at])
            {
                for (var i = 0; i < items.Count; i++) ((uint*)to)[i] = PurrConvert.Place(items[i]);
            }
            return new PurrList { handle = (uint)entryCount };
        }

        // An entity field's handle: the entity a GameObject shows this frame, none for null or one that shows none
        public PurrEntityId Entity(GameObject shown)
        {
            return runner != null ? runner.EntityOf(shown) : default;
        }

        // ...and a LocalEntity field's: the local entity a GameObject shows, none for one that shows a match entity
        public PurrLocalEntityId LocalEntity(GameObject shown)
        {
            return runner != null ? runner.LocalEntityOf(shown) : default;
        }

        public void Value<T>(T v) where T : unmanaged
        {
            if (value.Length < sizeof(T)) value = new byte[Math.Max(sizeof(T), value.Length * 2)];
            fixed (byte* to = value) *(T*)to = v;
            valueSize = sizeof(T);
        }

        // The value as its bytes, laid out as the schema has it, from where they were written (PurrRunner.CommandSend's)
        internal void Raw(byte* bytes, int size)
        {
            if (value.Length < size) value = new byte[Math.Max(size, value.Length * 2)];
            fixed (byte* to = value) Buffer.MemoryCopy(bytes, to, value.Length, size);
            valueSize = size;
        }

        // The command's bytes, the first `size` of what's given: valid until the next command is written.
        internal byte[] Bytes(out int size)
        {
            size = valueSize;
            if (entryCount == 0) return value;
            var table = 4 + entryCount * 8;
            size = valueSize + table + heldSize;
            if (packed.Length < size) packed = new byte[Math.Max(size, packed.Length * 2)];
            Buffer.BlockCopy(value, 0, packed, 0, valueSize);
            fixed (byte* p = packed)
            {
                var head = (uint*)(p + valueSize);
                head[0] = (uint)entryCount;
                for (var i = 0; i < entryCount; i++)
                {
                    head[1 + i * 2] = (uint)entries[i * 2];
                    head[2 + i * 2] = (uint)entries[i * 2 + 1];
                }
            }
            Buffer.BlockCopy(held, 0, packed, valueSize + table, heldSize);
            return packed;
        }
    }

    // What a handler of an event is told beside the event (On<T>((value, heard) => ...)): its tick, whether it was
    // verified, and what it was sent to. A PurrEvent of purr's C# has the same as its own properties; a struct (a data
    // struct of dev.purrnet.cheetah.generated's, or the game's own C#'s) has them here alone.
    public readonly struct PurrEventInfo
    {
        // The tick that sent it
        public readonly uint tick;
        // Heard once the server confirmed its tick (OnVerified); else as predicted, which a correction can turn out not
        // to have happened
        public readonly bool verified;
        // The entity it was sent to: its GameObject this frame (null for the world, or an entity that isn't shown), and
        // its handle
        public readonly GameObject target;
        public readonly PurrEntityId targetEntity;

        internal PurrEventInfo(uint tick, bool verified, GameObject target, PurrEntityId targetEntity)
        {
            this.tick = tick;
            this.verified = verified;
            this.target = target;
            this.targetEntity = targetEntity;
        }
    }

    // What hears one kind of the match's events: the handlers of PurrRunner.On or a PurrEntity's, each called with the
    // event as its own type (and what was heard of it, for a handler that takes it), with no reflection. A handler
    // added or taken away while they're told makes a new list, so the telling goes through the one it started with.
    internal abstract class PurrHearing
    {
        public abstract bool Empty { get; }
        public abstract int Count { get; }
        public abstract void Tell(object e, in PurrEventInfo heard, UnityEngine.Object context);

        // What `table` heard goes with its owner (a runner or a PurrEntity destroyed with handlers still on it): its
        // events are heard by that much less
        public static void Forget(Dictionary<Type, PurrHearing> table)
        {
            foreach (var pair in table)
            {
                if (!heardBy.TryGetValue(pair.Key, out var count) || count <= 0) continue;
                var left = Math.Max(0, count - pair.Value.Count);
                heardBy[pair.Key] = left;
                if (left == 0) Version++;
            }
            table.Clear();
        }

        // How many handlers hear each kind of event, the runner's and every PurrEntity's: an event nothing hears isn't
        // read from the match
        static readonly Dictionary<Type, int> heardBy = new Dictionary<Type, int>();

        // Moves as a kind gets its first handler or loses its last
        public static int Version { get; private set; }

        // Whether any was asked for that waits for confirmation (OnVerified), in this Play
        public static bool Verified { get; private set; }

        public static bool Heard(Type kind)
        {
            return heardBy.TryGetValue(kind, out var count) && count > 0;
        }

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void ForgetHeard()
        {
            heardBy.Clear();
            Version++;
            Verified = false;
        }

        // Adds or takes away `heard` in `table`'s handlers of `T`
        public static void Listen<T>(Dictionary<Type, PurrHearing> table, Action<T> heard, bool on)
        {
            Listen<T>(table, (Delegate)heard, on);
        }

        public static void Listen<T>(Dictionary<Type, PurrHearing> table, Action<T, PurrEventInfo> heard, bool on)
        {
            Listen<T>(table, (Delegate)heard, on);
        }

        // ...in a table of those that wait for confirmation
        public static void ListenVerified<T>(Dictionary<Type, PurrHearing> table, Delegate heard)
        {
            Verified = true;
            Listen<T>(table, heard, true);
        }

        static void Listen<T>(Dictionary<Type, PurrHearing> table, Delegate heard, bool on)
        {
            if (heard == null) return;
            if (!table.TryGetValue(typeof(T), out var had))
            {
                if (!on) return;
                table[typeof(T)] = had = new PurrHearing<T>();
            }
            var typed = (PurrHearing<T>)had;
            heardBy.TryGetValue(typeof(T), out var count);
            if (on)
            {
                typed.Add(heard);
                heardBy[typeof(T)] = count + 1;
                if (count == 0) Version++;
            }
            else if (typed.Remove(heard) && count > 0)
            {
                heardBy[typeof(T)] = count - 1;
                if (count == 1) Version++;
            }
            if (typed.Empty) table.Remove(typeof(T));
        }

        // Whether anything in `table` hears events of `kind`
        public static bool Hears(Dictionary<Type, PurrHearing> table, Type kind)
        {
            return table.Count > 0 && table.ContainsKey(kind);
        }

        public static void Tell(Dictionary<Type, PurrHearing> table, Type kind, object e, in PurrEventInfo heard, UnityEngine.Object context)
        {
            if (table.Count > 0 && table.TryGetValue(kind, out var hearing)) hearing.Tell(e, heard, context);
        }
    }

    // T: a PurrEvent of purr's C#, or a struct (PurrTypes.ValueEvent). Each handler an Action<T> or an
    // Action<T, PurrEventInfo>.
    internal sealed class PurrHearing<T> : PurrHearing
    {
        Delegate[] handlers = Array.Empty<Delegate>();

        public override bool Empty => handlers.Length == 0;
        public override int Count => handlers.Length;

        public void Add(Delegate heard)
        {
            var next = new Delegate[handlers.Length + 1];
            Array.Copy(handlers, next, handlers.Length);
            next[handlers.Length] = heard;
            handlers = next;
        }

        // False where it wasn't among them
        public bool Remove(Delegate heard)
        {
            var at = Array.LastIndexOf(handlers, heard); // The last one added, as taking a delegate away does
            if (at < 0) return false;
            var next = new Delegate[handlers.Length - 1];
            Array.Copy(handlers, next, at);
            Array.Copy(handlers, at + 1, next, at, next.Length - at);
            handlers = next;
            return true;
        }

        public override void Tell(object e, in PurrEventInfo heard, UnityEngine.Object context)
        {
            var told = handlers;
            var typed = (T)e;
            for (var i = 0; i < told.Length; i++)
            {
                try
                {
                    if (told[i] is Action<T> plain) plain(typed);
                    else ((Action<T, PurrEventInfo>)told[i])(typed, heard);
                }
                catch (Exception thrown)
                {
                    Debug.LogException(thrown, context); // One handler's mistake doesn't keep the rest from hearing
                }
            }
        }
    }

    // The generated components, singletons and events, by their Purr names, and the schema they were generated from:
    // the runner reads live values only into those of the build it runs.
    public static class PurrTypes
    {
        static readonly Dictionary<string, Type> byName = new Dictionary<string, Type>();
        static readonly Dictionary<Type, string> names = new Dictionary<Type, string>();
        static readonly Dictionary<string, Func<object>> makers = new Dictionary<string, Func<object>>();

        public static ulong Hash { get; private set; }

        // Counts each registration: what was found by name before is looked for again once it moves
        public static int Version { get; private set; }

        // `make` makes one of a singleton or an event, which the runner makes itself: none for a component, which
        // Unity makes.
        public static void Register(string hash, string name, Type type, Func<object> make = null)
        {
            Hash = ulong.TryParse(hash, System.Globalization.NumberStyles.HexNumber, null, out var h) ? h : 0;
            byName[name] = type;
            names[type] = name;
            if (make != null) makers[name] = make;
            else makers.Remove(name);
            Version++;
        }

        public static Type Of(string name)
        {
            return name != null && byName.TryGetValue(name, out var type) ? type : null;
        }

        // The Purr name of a generated class, or null for a type that isn't one
        public static string NameOf(Type type)
        {
            return type != null && names.TryGetValue(type, out var name) ? name : null;
        }

        // What makes one of the singleton or event named `name`, or null for one registered without
        internal static Func<object> Maker(string name)
        {
            return name != null && makers.TryGetValue(name, out var make) ? make : null;
        }

        // A data struct of dev.purrnet.cheetah.generated's (PurrNet.Cheetah.Game.Ball: the type game C# and scripts share) by its Purr name, with
        // what reads one from the schema's bytes: text, lists, maps, sets and entities as game C# has them. `had`, the
        // value read before, keeps its containers, filled again. `readLocal` reads its local fields ([Local]) from the
        // type's local part, for a component or singleton that has one.
        public static void Data<T>(string name, PurrDataReader<T> read, PurrDataReader<T> readLocal = null)
        {
            PurrData<T>.Name = name;
            PurrData<T>.Read = read;
            PurrData<T>.ReadLocal = readLocal;
            Version++;
        }

        // ...and what writes it into the local state (PurrEntity.Set, PurrRunner.Set): all of it, a local singleton's
        // (`write`), or its local fields (`writeLocal`), with what tells its match fields apart (`changed`)
        public static void DataWrites<T>(PurrDataWriter<T> write, PurrDataWriter<T> writeLocal, PurrDataChanged<T> changed)
        {
            PurrData<T>.Write = write;
            PurrData<T>.WriteLocal = writeLocal;
            PurrData<T>.Changed = changed;
            Version++;
        }

        // An event the game's C# declares, or a data struct of dev.purrnet.cheetah.generated's, as a handler of it is added: by its Purr
        // name (and a C#-declared one's namespace's and name, as the lowering names it). The runner reads it from then on.
        internal unsafe delegate object ValueReader(PurrSchema schema, byte* bytes, uint size, PurrPacket packet, PurrRunner runner);

        static readonly Dictionary<string, (Type kind, ValueReader read)> valueEvents = new Dictionary<string, (Type, ValueReader)>();

        internal static void ValueEvent<T>()
        {
            if (!typeof(T).IsValueType || valueEvents.ContainsKey(PurrValue<T>.PurrName)) return;
            unsafe
            {
                ValueReader read = (schema, bytes, size, packet, runner) => PurrValue<T>.Read(schema, bytes, size, packet, runner, default);
                valueEvents[PurrValue<T>.PurrName] = (typeof(T), read);
                if (PurrData<T>.Read == null) valueEvents[PurrValue<T>.Qualified] = (typeof(T), read);
            }
            Version++;
        }

        internal static bool ValueEventOf(string name, out Type kind, out ValueReader read)
        {
            kind = null;
            read = null;
            if (name == null || !valueEvents.TryGetValue(name, out var found)) return false;
            kind = found.kind;
            read = found.read;
            return true;
        }
    }
}
