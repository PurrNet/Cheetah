// A stand-in for the running game: what the package's runtime answers the woven code with in Unity (IdentityHost),
// over a schema the tests write and bytes the tests read back. Nothing here allocates once a command has been sent
// once, so a test can count what the woven code itself allocates.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    // One type of the stand-in's schema: a component, its local fields, a struct or a command, and where its fields are
    sealed class Laid
    {
        public string Name, What;
        public int Size;
        public string Local; // The type of a component's local fields, by its name: null for one with none
        public readonly List<(string Name, int Offset, int Size, string Kind)> Fields = new List<(string, int, int, string)>();
        public readonly Dictionary<string, string> Of = new Dictionary<string, string>(); // A struct field's type, by the field
        public readonly Dictionary<string, int> Element = new Dictionary<string, int>();  // A list field's element's bytes

        public Laid(string name, string what, int size, string local = null)
        {
            Name = name;
            What = what;
            Size = size;
            Local = local;
        }

        public Laid With(string name, int offset, int size, string kind, string of = null, int element = 0)
        {
            Fields.Add((name, offset, size, kind));
            if (of != null) Of[name] = of;
            if (element != 0) Element[name] = element;
            return this;
        }

        public int At(string name)
        {
            foreach (var field in Fields)
            {
                if (field.Name == name) return field.Offset;
            }
            throw new InvalidOperationException($"the test's schema has no {Name}.{name}");
        }
    }

    sealed unsafe class Host : Sim.IdentityHost, IDisposable
    {
        public readonly List<Laid> Types = new List<Laid>();
        public readonly Dictionary<Type, string> Components = new Dictionary<Type, string>();
        public readonly List<string> Said = new List<string>();
        public readonly List<object> SaidAbout = new List<object>();
        public readonly string[] Texts = new string[16];   // The frame's texts, by handle
        public readonly string[] Held = new string[16];    // A command's texts, by handle
        public int HeldCount;
        public readonly byte[] HeldItems = new byte[256];
        public int HeldBytes;
        public readonly string[] LocalHeld = new string[16]; // The texts of the local fields being written, by handle
        public int LocalHeldCount;
        // The frame's lists, by handle: where their elements are and how many bytes they are in all
        public readonly Dictionary<int, (IntPtr At, int Bytes)> Lists = new Dictionary<int, (IntPtr, int)>();
        // The frame's entities: the classes on the GameObject showing each, the types each has, and its components
        // that are structs
        public readonly Dictionary<Sim.Entity, Sim.SimulatedIdentity[]> Shown = new Dictionary<Sim.Entity, Sim.SimulatedIdentity[]>();
        public readonly Dictionary<Sim.Entity, HashSet<int>> Entities = new Dictionary<Sim.Entity, HashSet<int>>();
        public readonly Dictionary<(Sim.Entity, Type), object> Values = new Dictionary<(Sim.Entity, Type), object>();
        public int Looked; // How many times an entity's GameObject was looked up
        // The assets of each ScriptableObject class of the game's that the build baked as its data type's rows, by the
        // rows' numbers, and how many times they were asked for
        public readonly Dictionary<Type, UnityEngine.Object[]> AssetsOf = new Dictionary<Type, UnityEngine.Object[]>();
        public int AssetsAsked;
        public bool Refuse;                                 // The game takes no command
        // The match's singletons, by type, and the running game's events: each one's type and bytes
        public readonly Dictionary<Type, object> Singles = new Dictionary<Type, object>();
        public readonly Dictionary<Type, (int Type, uint Size)> Events = new Dictionary<Type, (int, uint)>();

        // The game's workers, by the names their code has there, and each call begun: what it was given, its priority,
        // whether it was ended, and how the test gives its result
        public readonly HashSet<string> Workers = new HashSet<string>();
        public sealed class Work
        {
            public string Name;
            public int Priority;
            public readonly List<object> Given = new List<object>();
            public bool Ended;
            public Action<object> Finish;
        }
        public readonly List<Work> Works = new List<Work>();
        Work beginning;

        internal override bool WorkBegin(Sim.IdentityWorker worker)
        {
            if (!Workers.Contains(worker.Name)) return false;
            worker.Host = this;
            beginning = new Work { Name = worker.Name, Priority = worker.Priority };
            return true;
        }

        internal override void WorkGive<P>(Sim.IdentityWorker worker, int input, P value)
        {
            if (input == beginning.Given.Count && worker.Inputs.Length > input) beginning.Given.Add(value);
        }

        public bool RefuseWork; // The game takes no work

        internal override bool WorkStart<T>(Sim.IdentityWorker worker, out Sim.PurrTask<T> task)
        {
            task = default;
            if (RefuseWork) return false;
            Works.Add(beginning);
            var state = new Sim.TaskState<T> { work = (ulong)Works.Count, host = this };
            beginning.Finish = value =>
            {
                state.value = (T)value;
                state.Finish();
            };
            task = new Sim.PurrTask<T>(state);
            return true;
        }

        internal override void WorkPriority(ulong work, Sim.WorkerPriority priority) => Works[(int)work - 1].Priority = (int)priority;
        internal override void WorkEnd(ulong work) => Works[(int)work - 1].Ended = true;

        // The command last sent, and how many were
        public int Sent, SentType = -1, SentSize;
        public Sim.Entity SentTarget;
        public readonly byte* Bytes;
        const int Room = 256;

        public Host()
        {
            Bytes = (byte*)Marshal.AllocHGlobal(Room);
        }

        public void Dispose()
        {
            Marshal.FreeHGlobal((IntPtr)Bytes);
        }

        public int Index(string name)
        {
            for (var i = 0; i < Types.Count; i++)
            {
                if (Types[i].Name == name) return i;
            }
            return -1;
        }

        public Laid Named(string name) => Types[Index(name)];

        internal override int TypeOf(Type type) => Components.TryGetValue(type, out var name) ? Index(name) : -1;

        // The match's players: PurrNet's id of each place
        public readonly Dictionary<uint, ulong> Players = new Dictionary<uint, ulong>();

        internal override PurrNet.PlayerID Player(uint place) => Players.TryGetValue(place, out var id) ? new PurrNet.PlayerID(id, false) : default;

        internal override uint Place(PurrNet.PlayerID player)
        {
            foreach (var one in Players)
            {
                if (one.Value == player.id.value) return one.Key;
            }
            return 0;
        }

        internal override bool Has(object view, int type) => view is HashSet<int> has && has.Contains(type);

        internal override bool Has(Sim.Entity entity, int type) => Entities.TryGetValue(entity, out var has) && has.Contains(type);

        public readonly HashSet<Sim.Entity> Left = new HashSet<Sim.Entity>(); // Entities the frame has no more

        internal override bool There(Sim.Entity entity) => !Left.Contains(entity);

        internal override Sim.SimulatedIdentity[] Beside(Sim.Entity entity)
        {
            Looked++;
            return Shown.TryGetValue(entity, out var beside) ? beside : null;
        }

        internal override Sim.ValueReader<T> ValuesOf<T>() => new Finds<T>(this);

        sealed class Finds<T> : Sim.ValueReader<T> where T : struct
        {
            readonly Host host;

            internal Finds(Host host) => this.host = host;

            internal override bool Read(Sim.Entity entity, ref T value)
            {
                if (!host.Values.TryGetValue((entity, typeof(T)), out var found)) return false;
                value = (T)found;
                return true;
            }

            internal override bool Read(Sim.SimulatedIdentity one, ref T value) => Read(one.shown, ref value);
        }

        internal override T Single<T>() => Singles.TryGetValue(typeof(T), out var found) ? (T)found : default;

        // The confirmed world's values, as a plain [View]'s [Verified] parameters read them
        public readonly Dictionary<(Sim.Entity, Type), object> Confirmed = new Dictionary<(Sim.Entity, Type), object>();
        public readonly Dictionary<Type, object> ConfirmedSingles = new Dictionary<Type, object>();
        public readonly Dictionary<int, List<Sim.Entity>> ConfirmedRows = new Dictionary<int, List<Sim.Entity>>();

        internal override bool FindVerified<T>(Sim.Entity entity, ref T value)
        {
            if (!Confirmed.TryGetValue((entity, typeof(T)), out var found)) return false;
            value = (T)found;
            return true;
        }

        internal override T SingleVerified<T>() => ConfirmedSingles.TryGetValue(typeof(T), out var found) ? (T)found : default;

        internal override void VerifiedRows(int type, List<Sim.Entity> into)
        {
            if (ConfirmedRows.TryGetValue(type, out var rows)) into.AddRange(rows);
        }

        // A singleton written back (a static [View]'s `ref` one), and how many times
        public int SetSingles;
        internal override void SetSingle<T>(T value)
        {
            Singles[typeof(T)] = value;
            SetSingles++;
        }

        // Each entity's owner's place (this machine's is LocalPlayerPlace)
        public readonly Dictionary<Sim.Entity, uint> EntityOwners = new Dictionary<Sim.Entity, uint>();
        internal override uint OwnerPlace(Sim.Entity entity) => EntityOwners.TryGetValue(entity, out var place) ? place : 0;

        internal override int EventOf<T>(out uint size)
        {
            size = 0;
            if (!Events.TryGetValue(typeof(T), out var found)) return -1;
            size = found.Size;
            return found.Type;
        }

        internal override Sim.HeardReader<T> HeardOf<T>() => new Hears<T>();

        sealed class Hears<T> : Sim.HeardReader<T>
        {
            internal override T Read(IntPtr bytes, uint size) => size == 0 ? default : System.Runtime.CompilerServices.Unsafe.ReadUnaligned<T>((void*)bytes);
        }

        internal override int ChangedEventOf(string eventName, out uint size, out int[] at, out int[] shapes)
        {
            size = 0;
            at = shapes = null;
            var index = Index(eventName);
            if (index < 0 || Types[index].What != "event" || Types[index].Fields.Count < 2) return -1;
            var type = Types[index];
            at = new int[2];
            for (int i = 0; i < at.Length; i++)
            {
                var field = type.Fields[i];
                at[i] = field.Kind == "enum" ? field.Offset | (field.Size << 24) : field.Offset;
            }
            size = (uint)type.Size;
            return index;
        }

        internal override T ReadValue<T>(IntPtr bytes, int offset) =>
            bytes == IntPtr.Zero ? default : System.Runtime.CompilerServices.Unsafe.ReadUnaligned<T>((byte*)bytes + offset);

        // A field read whole: where the test says it was bound (-1: it can't be read), and what it says is there, handed
        // what the field has and what the last read stored
        public Func<Type, int, int> Binds;
        public Func<int, object, object, object> Reads;

        internal override int BindCollection(Type type, int shape, int offset) => Binds == null ? -1 : Binds(type, offset);

        internal override T ReadKept<T>(IntPtr row, int slot, T had, T kept) => Reads == null ? had : (T)Reads(slot, had, kept);

        internal override int LocalOf(int type, out int size)
        {
            var index = type < 0 || type >= Types.Count || Types[type].Local == null ? -1 : Index(Types[type].Local);
            size = index < 0 ? 0 : Types[index].Size;
            return index;
        }

        internal override int TypeNamed(string name, out int size, out string kind)
        {
            var index = Index(name);
            size = index < 0 ? 0 : Types[index].Size;
            kind = index < 0 ? null : Types[index].What;
            return index;
        }

        internal override bool Field(int type, string field, out int offset, out int size, out string kind, out int of, out int element, out string purr,
            out int shape)
        {
            offset = size = element = 0;
            of = shape = -1;
            kind = purr = null;
            if (type < 0 || type >= Types.Count) return false;
            foreach (var has in Types[type].Fields)
            {
                if (has.Name != field) continue;
                offset = has.Offset;
                size = has.Size;
                kind = has.Kind;
                if (Types[type].Of.TryGetValue(field, out var named) && has.Kind == "struct") of = Index(named);
                if (Types[type].Element.TryGetValue(field, out element))
                {
                    purr = named != null ? $"List<{named}>" : "List<...>";
                    var held = named != null ? Index(named) : -1;
                    if (held >= 0 && Types[held].Size == element) of = held;
                }
                // A player is four plain bytes the game names PlayerID
                if (has.Kind == "PlayerID")
                {
                    kind = "plain";
                    purr = "PlayerID";
                }
                // A character is four too, and a list's elements as wide
                if (has.Kind == "char")
                {
                    kind = "plain";
                    purr = "char";
                }
                return true;
            }
            return false;
        }

        internal override IntPtr List(int handle, int size, out int count)
        {
            count = 0;
            if (size <= 0 || !Lists.TryGetValue(handle, out var list)) return IntPtr.Zero;
            count = list.Bytes / size;
            return list.At;
        }

        // A list of plain values taken whole, as the package's runtime takes one in Unity (PurrIdentities' Host.Store):
        // only with `Whole`, so the tests run the fill's own loop too. How many were offered, how many of those
        // held the frame's elements already and were left as they were, and how many had no room.
        public bool Whole;
        public int Offered, Alike, NoRoom;

        // .NET's List<T>, by its own fields in their order
        sealed class ListParts
        {
#pragma warning disable 0649 // Never assigned: a List<T>'s own, read through it
            public Array Items;
#pragma warning restore 0649
            public int Size;
            public int Version;
        }

        internal override bool Store(object list, int handle, int size)
        {
            if (!Whole) return false;
            Offered++;
            var from = (byte*)List(handle, size, out var count);
            var parts = System.Runtime.CompilerServices.Unsafe.As<ListParts>(list);
            if (count == 0)
            {
                if (parts.Size == 0) Alike++;
                else
                {
                    parts.Size = 0;
                    parts.Version++;
                }
                return true;
            }
            if (parts.Items == null || parts.Items.Length < count)
            {
                NoRoom++;
                return false;
            }
            var bytes = count * size;
            fixed (byte* own = &MemoryMarshal.GetArrayDataReference(parts.Items))
            {
                if (parts.Size == count && new ReadOnlySpan<byte>(own, bytes).SequenceEqual(new ReadOnlySpan<byte>(from, bytes)))
                {
                    Alike++;
                    return true;
                }
                Buffer.MemoryCopy(from, own, bytes, bytes);
            }
            parts.Size = count;
            parts.Version++;
            return true;
        }

        internal override int LocalHold(string text)
        {
            LocalHeld[++LocalHeldCount] = text;
            return LocalHeldCount;
        }

        internal override string Text(int handle, string had)
        {
            var text = handle > 0 && handle < Texts.Length ? Texts[handle] ?? "" : "";
            return had == text ? had : text;
        }

        internal override IntPtr Begin(int size)
        {
            if (size > Room) return IntPtr.Zero;
            new Span<byte>(Bytes, Room).Clear();
            HeldCount = 0;
            HeldBytes = 0;
            return (IntPtr)Bytes;
        }

        internal override int Hold(string text)
        {
            if (string.IsNullOrEmpty(text)) return 0;
            Held[++HeldCount] = text;
            return HeldCount;
        }

        internal override byte[] CommandItems(int bytes, out int start, out int handle)
        {
            start = HeldBytes;
            HeldBytes += bytes;
            handle = ++HeldCount;
            return HeldItems;
        }

        internal string Why = "this machine is in no match.";
        internal override string Refused() => Why;

        internal override bool Send(int type, Sim.Entity target, int size)
        {
            if (Refuse) return false;
            Sent++;
            SentType = type;
            SentTarget = target;
            SentSize = size;
            return true;
        }

        internal override UnityEngine.Object[] Assets(Type type)
        {
            AssetsAsked++;
            return AssetsOf.TryGetValue(type, out var assets) ? assets : null;
        }

        internal override void Say(string message, object about)
        {
            Said.Add(message);
            SaidAbout.Add(about);
        }

        // The match's bodies, by the PurrRigidbody plain C# reaches each through (Bodies.cs): one not here is on an object
        // no entity shows. By the reference, as the runtime finds the object's entity: the stand-in Object's Equals says
        // nothing.
        public readonly Dictionary<object, Sim.IdentityBody> Bodies = new Dictionary<object, Sim.IdentityBody>(ReferenceEqualityComparer.Instance);
        public int BodiesAsked;

        internal override bool Body(UnityEngine.Component of, out Sim.IdentityBody body)
        {
            BodiesAsked++;
            return Bodies.TryGetValue(of, out body);
        }

        public readonly Dictionary<object, uint> Owners = new Dictionary<object, uint>(ReferenceEqualityComparer.Instance);
        public uint LocalPlayerPlace;
        public int OwnerAsked;

        internal override uint OwnerPlace(object view)
        {
            OwnerAsked++;
            return Owners.TryGetValue(view, out var place) ? place : 0;
        }

        internal override uint LocalPlace() => LocalPlayerPlace;

        // ...and the 2D bodies and joints, by the PurrRigidbody2D or the joint component plain C# reaches each through;
        // a joint's with the kind it was asked by, which the stand-in checks against what the test says it is
        public readonly Dictionary<object, Sim.IdentityBody2D> Bodies2D = new Dictionary<object, Sim.IdentityBody2D>(ReferenceEqualityComparer.Instance);
        public readonly Dictionary<object, (string Settings, int Sprung, Sim.IdentityJoint2D Held)> Joints2D = new Dictionary<object, (string, int, Sim.IdentityJoint2D)>(ReferenceEqualityComparer.Instance);

        internal override bool Body2D(UnityEngine.Component of, out Sim.IdentityBody2D body)
        {
            BodiesAsked++;
            return Bodies2D.TryGetValue(of, out body);
        }

        internal override bool Joint2D(UnityEngine.Component joint, string settings, int sprung, out Sim.IdentityJoint2D held)
        {
            BodiesAsked++;
            held = default;
            if (!Joints2D.TryGetValue(joint, out var known) || known.Settings != settings || known.Sprung != sprung) return false;
            held = known.Held;
            return true;
        }

        // ...and the 3D joints, by the joint component, with the kind each is asked by (null for a configurable joint's)
        public readonly Dictionary<object, (string Settings, Sim.IdentityJoint3D Held)> Joints3D = new Dictionary<object, (string, Sim.IdentityJoint3D)>(ReferenceEqualityComparer.Instance);

        internal override bool Joint3D(UnityEngine.Component joint, string settings, out Sim.IdentityJoint3D held)
        {
            BodiesAsked++;
            held = default;
            if (!Joints3D.TryGetValue(joint, out var known) || known.Settings != settings) return false;
            held = known.Held;
            return true;
        }

        // The bodies and wheels a class's fields name, by the entity of the object each is on, and how many times one was
        // looked for
        public readonly Dictionary<Sim.Entity, UnityEngine.Component> BodiesOn = new Dictionary<Sim.Entity, UnityEngine.Component>();

        internal override T BodyOn<T>(Sim.Entity entity)
        {
            Looked++;
            return BodiesOn.TryGetValue(entity, out var found) ? found as T : null;
        }

        internal override Sim.Entity EntityOf(UnityEngine.Component body)
        {
            foreach (var one in BodiesOn)
            {
                if (ReferenceEquals(one.Value, body)) return one.Key;
            }
            return default;
        }

        // ...and its wheels, by the PurrWheelCollider
        public readonly Dictionary<object, Sim.IdentityWheel> Wheels = new Dictionary<object, Sim.IdentityWheel>(ReferenceEqualityComparer.Instance);

        internal override bool Wheel(UnityEngine.Component of, out Sim.IdentityWheel wheel)
        {
            BodiesAsked++;
            return Wheels.TryGetValue(of, out wheel);
        }

        // ...and its cars, by the PurrCar
        public readonly Dictionary<object, Sim.IdentityCar> Cars = new Dictionary<object, Sim.IdentityCar>(ReferenceEqualityComparer.Instance);

        internal override bool Car(UnityEngine.Component of, out Sim.IdentityCar car)
        {
            BodiesAsked++;
            return Cars.TryGetValue(of, out car);
        }

        // ...and its 2D characters, by the PurrCharacterController2D
        public readonly Dictionary<object, Sim.IdentityController2D> Controllers2D = new Dictionary<object, Sim.IdentityController2D>(ReferenceEqualityComparer.Instance);

        internal override bool Controller2D(UnityEngine.Component of, out Sim.IdentityController2D controller)
        {
            BodiesAsked++;
            return Controllers2D.TryGetValue(of, out controller);
        }

        internal override bool Shows(UnityEngine.Component of) =>
            Bodies.ContainsKey(of) || Bodies2D.ContainsKey(of) || Joints2D.ContainsKey(of) || Joints3D.ContainsKey(of) || Wheels.ContainsKey(of) || Cars.ContainsKey(of) || Controllers2D.ContainsKey(of);
    }
}
