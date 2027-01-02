// Unity's side of the game's simulated classes (SimulatedIdentity): each one on a GameObject that shows an entity is
// told which entity that is, as the runner binds the object and lets it go; what plain C# asks of it or of an Entity
// (entity, HasComponent<T>(), GetComponent of another class or of a struct component, a [Command] method called) is
// answered from the frame in hand and the running game; each frame, before any other script's Update, the fields
// plain C# reads are stored from the frame's packet by the code the package's post-processor wrote into the game's
// assemblies (Editor/CodeGen): numbers, text, references to other entities as their objects' classes, lists and the
// game's own structs, and [Local] fields from the component's local part (Locals, below); and what plain C# wrote in
// a [Local] field the simulation's own code reads is sent to the game as the next frame starts (Send, below).
//
// Each frame costs what is read and written, and of that what changed: a class no plain code reads, runs, asks for or
// refers to is never gone through, and its component isn't asked of the match. A class that is costs three passes
// over its instances and its rows, with no lookup by name and nothing made (Placed, below), in a frame where
// something it shows changed; in any other it costs one comparison of its rows' bytes with the last frame's
// (Unchanged, below). A list of plain values is taken whole, and left as it is where it holds the frame's elements
// already (Host.Store). A frame nothing wrote a [Local] field in tests one count.

using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using UnsafeUtility = Unity.Collections.LowLevel.Unsafe.UnsafeUtility;

// This namespace is inside PurrNet.Cheetah, so a bare Math, Debug, Time, File or Path here is the API's own, which
// simulated code is written against and which does nothing when called: System's and Unity's are named in full.

// The identities project's tests (unity/Identities) start a match the way Play does, from the scene they loaded
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("Identities.Tests")]
[assembly: System.Runtime.CompilerServices.InternalsVisibleTo("Identities.Record")]

namespace PurrNet.Cheetah.Unity
{
    public static unsafe partial class PurrIdentities
    {
        // What the API's members and the woven code ask (PurrNet.Cheetah.Identity.Host.cs): the running game's
        sealed partial class Host : IdentityHost
        {
            internal PurrRunner Runner;
            IntPtr scratch; // Where a command's value is written, until it is sent
            int room;

            // The schema's type of a C# type by its name as the lowering writes a simulated class's component (its
            // namespace's and name: Arena.Fighter), then by its own name alone, which is what one of Purr's own is
            // (Transform)
            internal override int TypeOf(Type type)
            {
                var schema = Runner != null ? Runner.schema : null;
                if (schema == null) return -1;
                var index = string.IsNullOrEmpty(type.Namespace) ? -1 : schema.TypeIndex(type.Namespace + "." + type.Name);
                return index >= 0 ? index : schema.TypeIndex(type.Name);
            }

            internal override PlayerID Player(uint place) => Runner != null ? Runner.PlayerOf(place) : default;

            internal override uint Place(PlayerID player) => Runner != null ? Runner.PlaceOf(player) : 0;

            // Asking reads the type from the match from here on: this frame's packet is written again with it the
            // first time, so the first answer is this frame's too
            internal override bool Has(object view, int type)
            {
                var shown = (PurrEntity)view;
                var runner = shown.runner;
                return runner != null && shown.Row >= 0 && runner.RowOf(type, shown.Row) >= 0;
            }

            // ...of an entity by its handle, whether a GameObject shows it or not
            internal override bool Has(Entity entity, int type)
            {
                var runner = Runner;
                if (runner == null) return false;
                var place = runner.PlaceOf(entity.birth, entity.lineage);
                return place >= 0 && runner.RowOf(type, place) >= 0;
            }

            internal override bool There(Entity entity) => Runner != null && Runner.There(entity.birth, entity.lineage);

            // The simulated classes on the GameObject showing the entity, as Tell left them there
            internal override SimulatedIdentity[] Beside(Entity entity)
            {
                ViewObject(entity, out var beside);
                return beside;
            }

            internal override global::UnityEngine.Component ViewObject(Entity entity, out SimulatedIdentity[] beside)
            {
                var view = Runner != null ? Runner.ShownAs(entity.birth, entity.lineage) : null;
                beside = ReferenceEquals(view, null) ? null : view.Identities as SimulatedIdentity[];
                return view;
            }

            // The body or wheel on the GameObject showing the entity, asked of Unity once an object
            internal override T BodyOn<T>(Entity entity)
            {
                // (a link, of which an object may have any number, and whose second no GameObject shows)
                if (Runner != null && Runner.LinkOn(entity.birth, entity.lineage) is T link) return link;
                var view = Runner != null ? Runner.ShownAs(entity.birth, entity.lineage) : null;
                if (ReferenceEquals(view, null)) return null;
                if (view.Body is T kept && kept != null) return kept;
                if (view.Beside is T beside && beside != null) return beside;
                if (!view.TryGetComponent<T>(out var found)) return null;
                if (view.Body == null) view.Body = found;
                else view.Beside = found;
                return found;
            }

            internal override Entity EntityOf(global::UnityEngine.Component body)
            {
                var link = Runner != null ? Runner.LinkEntity(body) : default;
                if (!link.IsNull) return new Entity(link.birth, link.lineage);
                return body.TryGetComponent<PurrEntity>(out var view) && view.runner == Runner && view.Row >= 0 && !view.local
                    ? new Entity(view.entity.birth, view.entity.lineage) : default;
            }

            // A component that is a struct of the game's, read as PurrEntity.Get<T> reads it
            internal override ValueReader<T> ValuesOf<T>() => new Values<T>(this);

            sealed class Values<T> : ValueReader<T> where T : struct
            {
                readonly Host host;

                internal Values(Host host) => this.host = host;

                internal override bool Read(Entity entity, ref T value)
                {
                    var runner = host.Runner;
                    if (ReferenceEquals(runner, null)) return false;
                    var place = runner.PlaceOf(entity.birth, entity.lineage);
                    return place >= 0 && runner.Find(place, ref value);
                }

                internal override bool Read(SimulatedIdentity one, ref T value)
                {
                    var runner = host.Runner;
                    if (ReferenceEquals(runner, null)) return false;
                    return one.view is PurrEntity view && ReferenceEquals(view.runner, runner) && view.Row >= 0 && !view.local
                        ? runner.Find(view.Row, ref value)
                        : Read(one.shown, ref value);
                }
            }

            internal override T Single<T>()
            {
                return Runner != null ? Runner.Get<T>() : default;
            }

            internal override void SetSingle<T>(T value)
            {
                Runner?.Set(value);
            }

            // A plain [View]'s [Verified] values: the frame's confirmed packet (PurrRunner.Verified.cs)
            internal override bool FindVerified<T>(Entity entity, ref T value)
            {
                var runner = Runner;
                return runner != null && runner.FindVerified(entity.birth, entity.lineage, ref value);
            }

            internal override T SingleVerified<T>()
            {
                return Runner != null ? Runner.GetVerified<T>() : default;
            }

            internal override void VerifiedRows(int type, List<Entity> into)
            {
                var runner = Runner;
                if (runner == null) return;
                confirmedIds.Clear();
                runner.VerifiedRows(type, confirmedIds);
                for (var i = 0; i < confirmedIds.Count; i++) into.Add(new Entity(confirmedIds[i].birth, confirmedIds[i].lineage));
            }

            readonly List<PurrEntityId> confirmedIds = new List<PurrEntityId>();

            internal override uint OwnerPlace(Entity entity)
            {
                var runner = Runner;
                if (runner == null) return 0;
                var place = runner.PlaceOf(entity.birth, entity.lineage);
                return place >= 0 ? runner.OwnerPlaceOf(place) : 0;
            }

            internal override int EventOf<T>(out uint size)
            {
                size = 0;
                if (typeof(PurrEvent).IsAssignableFrom(typeof(T))) return Runner != null ? Runner.EventOf(typeof(T), out size) : -1;
                var schema = Runner != null ? Runner.schema : null;
                var index = PurrValue<T>.Index(schema);
                if (index < 0 || schema.types[index].kind != "event")
                {
                    size = 0;
                    return -1;
                }
                size = schema.types[index].size;
                return index;
            }

            internal override HeardReader<T> HeardOf<T>() =>
                typeof(PurrEvent).IsAssignableFrom(typeof(T)) ? new HearsClass<T>(this) : (HeardReader<T>)new Hears<T>(this);

            // A .purr file's event as an object of the class PurrNet.Cheetah.Authoring has of it, with its tick and its target
            sealed class HearsClass<T> : HeardReader<T>
            {
                readonly Host host;

                internal HearsClass(Host host) => this.host = host;

                internal override T Read(IntPtr bytes, uint size)
                {
                    var type = Runner != null ? Runner.EventOf(typeof(T), out _) : -1;
                    return type >= 0 ? (T)(object)Runner.EventOf(type, bytes, PurrViews.HeardAs) : default;
                }

                PurrRunner Runner => host.Runner;
            }

            // An event laid out in C# as in the game is its bytes; any other is read a field at a time
            sealed class Hears<T> : HeardReader<T>
            {
                readonly Host host;
                PurrSchema schema; // What `direct` is of
                uint of;
                bool direct;

                internal Hears(Host host) => this.host = host;

                internal override T Read(IntPtr bytes, uint size)
                {
                    var runner = host.Runner;
                    if (runner == null) return default;
                    if (!ReferenceEquals(schema, runner.schema) || of != size)
                    {
                        schema = runner.schema;
                        of = size;
                        direct = PurrValue<T>.Index(schema) >= 0 && PurrValue<T>.Direct(size);
                    }
                    if (direct) return UnsafeUtility.As<byte, T>(ref *(byte*)bytes);
                    return PurrValue<T>.Read(schema, (byte*)bytes, size, runner.HeardPacket, runner, default);
                }
            }

            internal override int ChangedEventOf(string eventName, out uint size, out int[] at, out int[] shapes)
            {
                size = 0;
                at = shapes = null;
                var schema = Runner != null ? Runner.schema : null;
                if (schema == null || string.IsNullOrEmpty(eventName)) return -1;
                var index = schema.TypeIndex(eventName);
                if (index < 0 || schema.types[index].kind != "event") return -1;
                var t = schema.types[index];
                if (t.fields.Length < 2) return -1;
                var offsets = new int[2];
                var kinds = new int[2];
                for (var i = 0; i < 2; i++)
                {
                    var f = t.fields[i];
                    if (f.size == 0 || (ulong)f.offset + f.size > t.size || f.offset >= 1u << 24) return -1;
                    offsets[i] = f.kind == "enum" ? (int)(f.offset | f.size << 24) : (int)f.offset;
                    kinds[i] = f.shape;
                }
                size = t.size;
                at = offsets;
                shapes = kinds;
                return index;
            }

            // What makes each class's objects for the handlers of changes, of `heldOf`'s build
            readonly Dictionary<(Type, int), PurrCodec> held = new Dictionary<(Type, int), PurrCodec>();
            PurrSchema heldOf;

            internal override T ReadHeld<T>(IntPtr bytes, int offset, int shape)
            {
                var runner = Runner;
                if (runner == null || bytes == IntPtr.Zero) return null;
                if (!ReferenceEquals(heldOf, runner.schema))
                {
                    heldOf = runner.schema;
                    held.Clear();
                }
                if (!held.TryGetValue((typeof(T), shape), out var codec)) held[(typeof(T), shape)] = codec = PurrCodecs.Make(typeof(T), heldOf, shape) as PurrCodec;
                if (!(codec is PurrCodec<T> of)) return null;
                var around = PurrAround.Open();
                try { return of.Read((byte*)bytes + offset, runner.HeardPacket, runner, null); }
                finally { around?.Close(); }
            }

            internal override T ReadValue<T>(IntPtr bytes, int offset)
            {
                if (Runner == null || bytes == IntPtr.Zero) return default;
                var schema = Runner.schema;
                var idx = PurrValue<T>.Index(schema);
                var sz = idx >= 0 && schema != null ? schema.types[idx].size : 0u;
                return PurrValue<T>.Read(schema, (byte*)bytes + offset, sz, Runner.HeardPacket, Runner, default);
            }

            internal override int TypeNamed(string name, out int size, out string kind)
            {
                var schema = Runner != null ? Runner.schema : null;
                var index = schema != null ? schema.TypeIndex(name) : -1;
                size = index < 0 ? 0 : (int)schema.types[index].size;
                kind = index < 0 ? null : schema.types[index].kind;
                return index;
            }

            internal override int LocalOf(int type, out int size)
            {
                var schema = Runner != null ? Runner.schema : null;
                size = 0;
                if (schema == null || (uint)type >= (uint)schema.types.Length) return -1;
                var local = schema.types[type].local;
                if ((uint)local >= (uint)schema.types.Length || schema.types[local].kind != "local") return -1;
                size = (int)schema.types[local].size;
                return local;
            }

            internal override bool Field(int type, string field, out int offset, out int size, out string kind, out int of, out int element, out string purr, out int shape)
            {
                var schema = Runner != null ? Runner.schema : null;
                var found = schema?.Type(type)?.Field(field);
                offset = found != null ? (int)found.offset : 0;
                size = found != null ? (int)found.size : 0;
                kind = found?.kind;
                of = found != null && (found.kind == "struct" || found.kind == "list") ? found.@ref : -1;
                element = found != null ? (int)found.element : 0;
                purr = found?.type;
                shape = found?.shape ?? -1;
                return found != null;
            }

            internal override string Text(int handle, string had)
            {
                return Runner != null ? Runner.packet.Text((uint)handle, had) : had;
            }

            internal readonly List<(int Offset, PurrCodec Codec)> Collections = new List<(int, PurrCodec)>();

            internal override int BindCollection(Type type, int shape, int offset)
            {
                if (!(PurrCodecs.Make(type, Runner.schema, shape) is PurrCodec codec)) return -1;
                Collections.Add((offset, codec));
                return Collections.Count - 1;
            }

            internal override T ReadKept<T>(IntPtr row, int slot, T had, T kept)
            {
                var field = Collections[slot];
                var codec = (PurrCodec<T>)field.Codec;
                return codec.Read((byte*)row + field.Offset, Runner.packet, Runner, codec.Mine(had, kept));
            }

            internal override IntPtr List(int handle, int size, out int count)
            {
                count = 0;
                return Runner != null && size > 0 ? (IntPtr)Runner.packet.List((uint)handle, (uint)size, out count) : IntPtr.Zero;
            }

            // A list of plain values taken whole: compared with the List<T>'s own array where it is, and copied
            // over it in one move where they differ. The compare and the copy are the machine's own, a fraction
            // of a nanosecond a byte where the fill's own loop costs several an element, and a list that holds
            // the frame's elements already isn't written at all (its version stays, and an enumeration of it
            // goes on). With no room for the frame's elements the fill adds them, so the list grows as a
            // List<T> does.
            internal override bool Store(object list, int handle, int size)
            {
                var runner = Runner;
                if (runner == null || size <= 0 || !ListParts.Known) return false;
                var from = runner.packet.List((uint)handle, (uint)size, out var count);
                var parts = UnsafeUtility.As<object, ListParts>(ref list);
                var items = parts.items;
                if (count == 0)
                {
                    if (parts.size == 0) return true;
                    parts.size = 0;
                    parts.version++;
                    return true;
                }
                if (items == null || items.Length < count) return false;
                var bytes = (long)count * size;
                fixed (byte* own = UnsafeUtility.As<Array, byte[]>(ref items))
                {
                    if (parts.size == count && UnsafeUtility.MemCmp(own, from, bytes) == 0) return true;
                    UnsafeUtility.MemCpy(own, from, bytes);
                }
                parts.size = count;
                parts.version++;
                return true;
            }

            internal override int LocalHold(string text)
            {
                return Runner != null ? (int)Runner.LocalHold(text) : 0;
            }

            internal override IntPtr Begin(int size)
            {
                var runner = Runner;
                if (runner == null) return IntPtr.Zero;
                if (scratch == IntPtr.Zero || room < size)
                {
                    if (scratch != IntPtr.Zero) Marshal.FreeHGlobal(scratch);
                    room = System.Math.Max(size, System.Math.Max(256, room * 2));
                    scratch = Marshal.AllocHGlobal(room);
                }
                new Span<byte>((void*)scratch, size).Clear();
                runner.CommandBegin();
                return scratch;
            }

            internal override int Hold(string text)
            {
                return Runner != null ? (int)Runner.CommandHold(text) : 0;
            }

            internal override byte[] CommandItems(int bytes, out int start, out int handle) =>
                Runner.CommandItems(bytes, out start, out handle);

            internal override bool Send(int type, Entity target, int size)
            {
                return Runner != null && Runner.CommandSend(type, target.birth, target.lineage, (byte*)scratch, size);
            }

            internal override string Refused() => Runner != null ? Runner.Refused() : "the game isn't running.";

            internal override void Say(string message, object about)
            {
                global::UnityEngine.Debug.LogError(message, about as global::UnityEngine.Object);
            }

            internal override uint OwnerPlace(object view)
            {
                var shown = view as PurrEntity;
                var runner = shown != null ? shown.runner : null;
                return runner != null && shown.Row >= 0 ? runner.OwnerPlaceOf(shown.Row) : 0;
            }

            internal override uint LocalPlace()
            {
                return ReferenceEquals(Runner, null) ? 0 : Runner.LocalPlayer;
            }

            readonly Dictionary<Type, (SimulatedIdentity One, int Binds, int Frame)> mine = new Dictionary<Type, (SimulatedIdentity, int, int)>();

            // Asked each frame until one is owned: the objects are gone through again where one came to show an entity,
            // and twice a second for one that changed hands
            internal override SimulatedIdentity Mine(Type type)
            {
                var frame = global::UnityEngine.Time.frameCount;
                if (mine.TryGetValue(type, out var kept) && kept.Binds == Binds && unchecked((uint)(frame - kept.Frame)) < 30 && (kept.One is null || kept.One.view != null))
                    return kept.One;
                SimulatedIdentity any = null, owned = null;
                if (Runner != null)
                    foreach (var view in Runner.Views)
                    {
                        if (view == null || !(view.Identities is SimulatedIdentity[] beside)) continue;
                        for (var i = 0; i < beside.Length && owned is null; i++)
                        {
                            if (!type.IsInstanceOfType(beside[i])) continue;
                            if (IsOwnerOf(beside[i])) owned = beside[i];
                            else any ??= beside[i];
                        }
                        if (!(owned is null)) break;
                    }
                mine[type] = (owned ?? any, Binds, frame);
                return owned ?? any;
            }

            // Its frame's packet, where each object's row is in it, which show one, and whose game it is
            internal int Moves = 1;
            PurrRunner movesOf;
            internal override int ShownAt
            {
                get
                {
                    var runner = Runner;
                    if (runner == null) return 0;
                    if (!ReferenceEquals(movesOf, runner))
                    {
                        movesOf = runner;
                        Moved();
                    }
                    return Moves;
                }
            }
            internal void Moved() => Moves = Moves == int.MaxValue ? 1 : Moves + 1;

            readonly Dictionary<Type, (SimulatedIdentity[] All, int Binds)> shownOf = new Dictionary<Type, (SimulatedIdentity[], int)>();
            readonly List<SimulatedIdentity> showing = new List<SimulatedIdentity>();

            internal override SimulatedIdentity[] ShownOf(Type type)
            {
                if (Runner == null) return Array.Empty<SimulatedIdentity>();
                if (shownOf.TryGetValue(type, out var kept) && kept.Binds == Binds) return kept.All;
                showing.Clear();
                foreach (var view in Runner.Views)
                {
                    if (view == null || !(view.Identities is SimulatedIdentity[] beside)) continue;
                    foreach (var one in beside)
                        if (type.IsInstanceOfType(one)) showing.Add(one);
                }
                var all = showing.ToArray();
                showing.Clear();
                shownOf[type] = (all, Binds);
                return all;
            }

            // Whether the object `of` is on shows an entity of this game this frame (the package's physics components'
            // writes from plain C#, which the match's own are left by: PurrKept)
            internal override bool Shows(global::UnityEngine.Component of)
            {
                var runner = Runner;
                return runner != null && of != null && of.TryGetComponent<PurrEntity>(out var view) && view.runner == runner && view.Row >= 0;
            }

            // The match's body of the object a PurrRigidbody is on: the object's PurrEntity, where it shows
            // an entity of this game this frame, and that entity's Body as the frame's packet has it
            internal override bool Body(global::UnityEngine.Component of, out IdentityBody body)
            {
                body = default;
                var runner = Runner;
                if (runner == null || of == null || !of.TryGetComponent<PurrEntity>(out var view) || view.runner != runner || view.Row < 0) return false;
                if (!runner.BodyOf(view.Row, out var shown)) return false;
                body.Velocity = shown.Velocity;
                body.AngularVelocity = shown.AngularVelocity;
                body.Position = shown.Position;
                body.Rotation = shown.Rotation;
                body.Kinematic = shown.Kinematic;
                body.Gravity = shown.Gravity;
                body.Asleep = shown.Asleep;
                body.LinearDamping = shown.LinearDamping;
                body.AngularDamping = shown.AngularDamping;
                body.Mass = shown.Mass;
                body.AutomaticCenterOfMass = shown.AutomaticCenterOfMass;
                body.CenterOfMass = shown.CenterOfMass;
                body.MaxAngularVelocity = shown.MaxAngularVelocity;
                body.Rewind = shown.Rewind;
                return true;
            }

            static IdentityBody Of(in PurrBody shown) => new IdentityBody
            {
                Velocity = shown.Velocity, AngularVelocity = shown.AngularVelocity, Position = shown.Position, Rotation = shown.Rotation,
                Kinematic = shown.Kinematic, Gravity = shown.Gravity, Asleep = shown.Asleep, LinearDamping = shown.LinearDamping,
                AngularDamping = shown.AngularDamping, Mass = shown.Mass, AutomaticCenterOfMass = shown.AutomaticCenterOfMass, CenterOfMass = shown.CenterOfMass, Rewind = shown.Rewind,
                MaxAngularVelocity = shown.MaxAngularVelocity,
            };

            static readonly List<global::UnityEngine.MonoBehaviour> jointsOn = new List<global::UnityEngine.MonoBehaviour>();

            // Whether a component is one of the package's 3D joints (a PurrJoint's), found by its base class's name: the
            // API's, which this assembly doesn't reference
            static bool IsJoint3D(object c) => c != null && c.GetType().BaseType?.FullName == "PurrNet.Cheetah.PurrJoint";

            // ...and of a 3D joint component: the object's joint of its kind, the one of its place among the object's
            // components of that class (purr unity bakes every one, in the Inspector's order), and its bodies, as the
            // frame's packet has them. A PurrConfigurableJoint (`settings` null, its kind its settings') is found among
            // all the object's joints, after those of the other four classes, which the bake writes first
            internal override bool Joint3D(global::UnityEngine.Component joint, string settings, out IdentityJoint3D held)
            {
                held = default;
                var runner = Runner;
                if (runner == null || joint == null || !joint.TryGetComponent<PurrEntity>(out var view) || view.runner != runner || view.Row < 0) return false;
                joint.GetComponents(jointsOn);
                var nth = 0;
                var before = true;
                foreach (var beside in jointsOn)
                {
                    if (ReferenceEquals(beside, joint)) before = false;
                    else if (beside.GetType() == joint.GetType()) nth += before ? 1 : 0;
                    else if (settings == null && IsJoint3D(beside)) nth++; // Every joint of another class, before or after
                }
                jointsOn.Clear();
                if (!runner.Joint3DOf(view.Row, settings, nth, out var shown)) return false;
                held.A = Of(shown.A);
                held.B = Of(shown.B);
                held.AnchorA = shown.AnchorA;
                held.AnchorB = shown.AnchorB;
                held.RotationA = shown.RotationA;
                held.RotationB = shown.RotationB;
                held.Force = shown.Force;
                held.Torque = shown.Torque;
                held.MeasuredForce = shown.MeasuredForce;
                held.MeasuredTorque = shown.MeasuredTorque;
                held.Enabled = shown.Enabled;
                held.Measured = shown.Measured;
                return true;
            }

            // ...and of a PurrRigidbody2D: that entity's Box2D Body as the frame's packet has it
            internal override bool Body2D(global::UnityEngine.Component of, out IdentityBody2D body)
            {
                body = default;
                var runner = Runner;
                if (runner == null || of == null || !of.TryGetComponent<PurrEntity>(out var view) || view.runner != runner || view.Row < 0) return false;
                if (!runner.Body2DOf(view.Row, out var shown)) return false;
                body = Of(shown);
                return true;
            }

            static IdentityBody2D Of(in PurrBody2D shown) => new IdentityBody2D
            {
                Position = shown.Position, Velocity = shown.Velocity, Angle = shown.Angle, Spin = shown.Spin, GravityScale = shown.GravityScale,
                LinearDamping = shown.LinearDamping, AngularDamping = shown.AngularDamping, Type = shown.Type, Asleep = shown.Asleep, Paused = shown.Paused, Rewind = shown.Rewind,
            };

            static readonly List<global::UnityEngine.Component> jointsBeside = new List<global::UnityEngine.Component>();

            // ...and of a 2D joint component: the object's joint of its kind, the one of its place among the object's
            // components of that kind that are on (purr unity bakes a joint that's on, in the Inspector's order), and
            // its bodies, as the frame's packet has them
            internal override bool Joint2D(global::UnityEngine.Component joint, string settings, int sprung, out IdentityJoint2D held)
            {
                held = default;
                var runner = Runner;
                if (runner == null || joint == null || !joint.TryGetComponent<PurrEntity>(out var view) || view.runner != runner || view.Row < 0) return false;
                joint.GetComponents(joint.GetType(), jointsBeside);
                var nth = 0;
                foreach (var beside in jointsBeside)
                {
                    if (ReferenceEquals(beside, joint)) break;
                    if (beside is global::UnityEngine.Behaviour on && on.enabled) nth++;
                }
                jointsBeside.Clear();
                if (!runner.Joint2DOf(view.Row, settings, sprung, nth, out var shown)) return false;
                held.A = Of(shown.A);
                held.B = Of(shown.B);
                held.AnchorA = shown.AnchorA;
                held.AnchorB = shown.AnchorB;
                held.AngleA = shown.AngleA;
                held.AngleB = shown.AngleB;
                held.Force = shown.Force;
                held.Torque = shown.Torque;
                held.Enabled = shown.Enabled;
                return true;
            }

            // The build's map the rows were last asked of: another moves `Baked`
            internal PurrUnityMap MapSeen;

            // The assets a ScriptableObject class's rows were baked from, by the build's map (PurrUnityMap.data): the
            // player's build's links to them, or in the editor the project's own. Asked once a class for each map.
            internal override global::UnityEngine.Object[] Assets(Type type)
            {
                var rows = Runner != null ? Runner.map?.DataOf(type)?.rows : null;
                if (rows == null) return null;
                var assets = new global::UnityEngine.Object[rows.Length + 1];
                string lacking = null;
                for (var i = 0; i < rows.Length; i++)
                {
                    var row = rows[i];
                    if (row == null) continue;
                    assets[i + 1] = PurrBuilt.AssetOf(row.guid, row.file);
                    if (assets[i + 1] == null) lacking ??= row.name;
                }
                if (lacking != null)
                    Say(global::UnityEngine.Application.isEditor
                        ? $"Purr: the {type.Name} asset {lacking} (and maybe others) is no longer in the project, so plain C# gets null for it until the game builds again."
                        : $"Purr: this player is missing the {type.Name} asset {lacking} (and maybe others), so plain C# gets null for it. Build the player again in Unity with the PurrNet Cheetah package.", null);
                return assets;
            }
        }

        // A List<T> as the runtime lays it out: its array, how many of it are the list's, and the count its
        // enumerators watch. .NET's own List<T> has these three fields in this order (Mono's, IL2CPP's and
        // CoreCLR's are one source, and Unity's own NoAllocHelpers reads a list the same way), so a List<T> read as
        // one of these has each where this says; and an array of plain values read as bytes starts at its first
        // element. Both are checked once against the runtime's own (Known), by the fields' places and by a list
        // made for it: where either isn't so, no list is taken whole and the fill stores each element.
        sealed class ListParts
        {
#pragma warning disable 0649 // Never assigned: a List<T>'s own fields, read through it
            internal Array items;
            internal int size;
            internal int version;
#pragma warning restore 0649

            internal static readonly bool Known = Check();

            static bool Check()
            {
                try
                {
                    const System.Reflection.BindingFlags any = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Public;
                    var theirs = new[] { "_items", "_size", "_version" };
                    var ours = new[] { nameof(items), nameof(size), nameof(version) };
                    for (var i = 0; i < theirs.Length; i++)
                    {
                        var their = typeof(List<long>).GetField(theirs[i], any);
                        var our = typeof(ListParts).GetField(ours[i], any);
                        if (their == null || our == null) return false;
                        if (their.FieldType != (i == 0 ? typeof(long[]) : typeof(int))) return false;
                        if (UnsafeUtility.GetFieldOffset(their) != UnsafeUtility.GetFieldOffset(our)) return false;
                    }
                    var probe = new List<long>(4) { 0x0123456789ABCDEF, -7 };
                    object one = probe;
                    var parts = UnsafeUtility.As<object, ListParts>(ref one);
                    if (parts.size != 2 || !(parts.items is long[] own) || own.Length != 4) return false;
                    var array = parts.items;
                    fixed (byte* at = UnsafeUtility.As<Array, byte[]>(ref array))
                    {
                        if (at == null || *(long*)at != 0x0123456789ABCDEF || *(long*)(at + 8) != -7) return false;
                        *(long*)(at + 16) = 9;
                    }
                    parts.size = 3;
                    parts.version++;
                    return probe.Count == 3 && probe[0] == 0x0123456789ABCDEF && probe[1] == -7 && probe[2] == 9;
                }
                catch (Exception)
                {
                    return false;
                }
            }
        }

        // What is kept beside a class the frame goes through, slot for slot with its instances (IdentityClass.Shown)
        sealed class Followed
        {
            internal PurrEntity[] Views = new PurrEntity[8]; // The GameObject each instance is on
            internal bool[] Here = new bool[8];              // Whether its entity had the component when last looked

            // What the class was last filled from, for a frame to tell that nothing it shows changed (Unchanged):
            // the bytes of its rows' values in the packet, of its local fields' section, and of which of the
            // packet's entities each row is, -1 for none kept; the object that showed each row's entity; whether
            // an instance was listed or taken out since; the runner's count of which objects show which entities
            // and this file's own, as they were; and which texts and lists the packet held, -1 where those weren't
            // looked at
            internal byte[] Seen = Array.Empty<byte>(), SeenLocal = Array.Empty<byte>(), Places = Array.Empty<byte>();
            internal int SeenSize = -1, SeenLocalSize = -1, PlacesSize = -1;
            // The packet's stamp of the rows the class was last gone through with (PurrPacket.Stamp), 0 for none: rows
            // with the same one are the same rows with the same values, which aren't looked at
            internal uint Stamp;
            internal PurrEntity[] RowViews = Array.Empty<PurrEntity>();
            internal int RowCount;
            // Where the class's rows were when a complete fill resolved every slot against them. For address
            // arithmetic only: that section may be gone (Rebase).
            internal IntPtr RowBase;
            internal bool Moved = true;
            internal int Shown = -1, Listing = -1, Held = -1;
            // A class whose rows are other bytes frame after frame isn't compared for a while (Unchanged): the
            // frames in a row it was found changed, and the frames left before it is compared again
            internal int Changing, Resting;
            internal bool Filled; // In the round in hand: the class was gone through, so what it lost and gained is followed
            internal int Fills;   // ...and how many times it was, for the tests to tell a frame that didn't
            // The instances listed since the class was last gone through, for a pass that goes through the rows that
            // changed alone (Rowwise) to find each one's row; `AddedOver` where they were too many to list
            internal readonly List<SimulatedIdentity> Added = new List<SimulatedIdentity>();
            internal bool AddedOver;
            internal int MatchRest; // Scattered slots: use the general mapping for a few whole fills.
            internal int Wholes; // How many more times it is gone through whole before its rows are told apart again

            internal void Forget()
            {
                RowBase = IntPtr.Zero;
                SeenSize = SeenLocalSize = PlacesSize = -1;
                Stamp = 0;
            }
        }

        static readonly Host host = new Host();
        static readonly List<SimulatedIdentity> found = new List<SimulatedIdentity>();
        static readonly List<IdentityClass> watched = new List<IdentityClass>(); // The classes each frame goes through
        static Followed[] followed = Array.Empty<Followed>();                     // By IdentityClass.Index
        static readonly List<(IdentityClass, PurrEntity)> gained = new List<(IdentityClass, PurrEntity)>();
        static int[] slotOf = Array.Empty<int>(); // By the packet's entity: where its instance of the class in hand is
        static int version = -1;                  // IdentityWeave.Version, as the classes were last found
        // Moves as an object starts or stops showing an entity, as an instance is listed or taken out of its class's
        // list, and as one is switched off or on: what a class's rows are found by, and what a reference to another
        // entity's class is answered from
        static int listing;

        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            IdentityHost.Current = null;
            host.Runner = null;
            // With the last Play's statics kept (no domain reload), nothing of it is listed still
            foreach (var c in IdentityWeave.All) Empty(c, false);
            version = -1;
            watched.Clear();
            StopSwitched();
            IdentityWeave.Forget(); // ...and nothing it wrote is waiting to be sent
            PurrRunner.ViewBound = Bound;
            PurrRunner.ClassesFit = Fit;
            PurrRunner.ViewUnbound = Unbound;
            PurrRunner.ViewDestroyed = Destroyed;
            PurrRunner.SchemaBound = Numbered;
            PurrRunner.Stopped = Stopped;
            PurrRunner.PacketMoved = PacketMoved;
            PurrRunner.ViewsPlaced = Placed;
            PurrRunner.BeforeFrame = Send;
            PurrRunner.Simulates = Simulates;
            PurrRunner.SimulatedOver = Over;
#if UNITY_EDITOR
            PurrRunner.Inspected = Inspect; // PurrIdentities.Inspect.cs
            PurrRunner.InspectedClasses = InspectedClasses;
            PurrRunner.InspectedAs = InspectedAs;
#endif
        }

        // The nearest object with a simulated class, `of`'s own or one above it: what a NetworkIdentity on a
        // simulated object is told by (PurrManagerNetwork's identities)
        static global::UnityEngine.GameObject Over(global::UnityEngine.Component of)
        {
            var over = of != null ? of.GetComponentInParent<SimulatedIdentity>(true) : null;
            return over != null ? over.gameObject : null;
        }

        static readonly List<global::UnityEngine.GameObject> sceneRoots = new List<global::UnityEngine.GameObject>();

        // A scene has an object of a simulated class: one a runner is made for where it loads after Play started
        // (PurrRunner.RunnerForLaterScenes)
        static bool Simulates(global::UnityEngine.SceneManagement.Scene scene)
        {
            var any = false;
            scene.GetRootGameObjects(sceneRoots);
            foreach (var root in sceneRoots) any |= root.GetComponentInChildren<SimulatedIdentity>(true) != null;
            sceneRoots.Clear();
            return any;
        }

        // A scene of simulated classes is a game to play: with no runner of its own, one is made as Play starts from
        // it, as the runner makes one for a scene of PurrEntity objects.
        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.AfterSceneLoad)]
        internal static void RunnerForOpenScenes()
        {
            if (global::UnityEngine.Object.FindAnyObjectByType<PurrRunner>() != null) return;
            var simulated = global::UnityEngine.Object.FindAnyObjectByType<SimulatedIdentity>();
            if (simulated != null) PurrRunner.MakeFor(simulated.gameObject.scene);
        }

        // Moves as an object comes to show an entity: a wheel's mesh with no PurrEntity is asked for one again by it
        // (PurrWheelsShown)
        internal static int Binds = 1;

        // The rows a PurrWheelCollider reads are other ones, until the frame's entities are placed (Placed)
        static void PacketMoved(PurrRunner runner)
        {
            host.Moved();
            if (ReferenceEquals(host.Runner, runner)) host.WheelsAt = 0;
        }

        // The running game's types are numbered (anew): what was kept of another numbering is asked again, and each
        // class the post-processor said is found in this game
        static void Numbered(PurrRunner runner)
        {
            host.Collections.Clear();
            host.Runner = runner;
            host.Generation++;
            host.WheelsAt = 0;
            host.MapSeen = runner.map;
            host.Baked++;
            IdentityHost.Current = host;
            refused = false;
            Find(runner);
        }

        // The build's map is another (the game was built again): a row may be another asset, so what plain C# is handed
        // for the rows is asked again (IdentityRows<T>), and each class is filled anew in the next pass, its rows'
        // bytes the same or not
        static void Rebaked(PurrRunner runner)
        {
            host.MapSeen = runner.map;
            host.Baked++;
            foreach (var c in watched)
            {
                if (c.Index < followed.Length) followed[c.Index]?.Forget();
            }
        }

        static void Stopped(PurrRunner runner)
        {
            if (host.Runner != runner) return;
            host.Collections.Clear();
            host.WorkStopped(); // What waits for a [Worker] waits for nothing now (PurrIdentities.Workers.cs)
            host.Runner = null;
            host.Generation++;
            host.WheelsAt = 0;
            IdentityHost.Current = null;
            // What is still listed is on objects that go with the game: they are let go as they are
            foreach (var c in IdentityWeave.All) Empty(c, false);
            watched.Clear();
            StopSwitched();
            version = -1;
            IdentityWeave.Forget(); // What was written and not sent had this game to go to
            PurrShown.Stopped();
            PurrViews.Stopped();
        }

        // Finds each class in the running game (IdentityClass.Resolve), asks the match for the component of each one
        // the frame goes through or plain C# writes a [Local] field of, and lists the instances already showing
        // entities: as a game starts, as another build of it comes in, and as an assembly said more
        // (IdentityWeave.Version)
        static void Find(PurrRunner runner)
        {
            version = IdentityWeave.Version;
            foreach (var c in IdentityWeave.All) Empty(c, true);
            watched.Clear();
            if (followed.Length < IdentityWeave.All.Count) Array.Resize(ref followed, IdentityWeave.All.Count);
            foreach (var c in IdentityWeave.All) c.Resolve(host, IdentityWeave.ReadElsewhere, IdentityWeave.Asked, IdentityWeave.WrittenTypes);
            // A class under one the frame goes through is gone through too (IdentityClass.Below)
            IdentityClass.Relate(IdentityWeave.All, IdentityWeave.Classes);
            foreach (var c in IdentityWeave.All)
            {
                if (c.Wanted) runner.Want(c.Component);
                if (!c.Watched) continue;
                followed[c.Index] ??= new Followed();
                watched.Add(c);
            }
            FindSwitched(runner); // Those whose scripts the simulation turns off (PurrIdentities.Enabled.cs)
            FindStatics(runner); // The classes' statics plain C# reads (PurrIdentities.Statics.cs)
            PurrShown.Found(runner, watched); // Which of them have shown lines, and which events are such lines
            PurrViews.Found(runner); // Which run [View] and [On<T>, Local] methods, and the events those hear
            if (watched.Count == 0) return;
            foreach (var view in runner.Views)
            {
                if (view == null || view.entity.local) continue;
                view.GetComponents(found);
                for (var i = 0; i < found.Count; i++)
                {
                    if (found[i].view != null) List(found[i], view);
                }
                found.Clear();
            }
        }

        // Lists none of a class's instances. One that was off because its entity had lost the component is as its
        // object was made again (`restore`), for the listing that follows to find as any other.
        static void Empty(IdentityClass c, bool restore)
        {
            var shown = c.Shown;
            var views = c.Index < followed.Length ? followed[c.Index]?.Views : null;
            for (var i = 0; i < c.Count; i++)
            {
                var one = shown[i];
                Out(one, c, restore);
                shown[i] = null;
                c.Rows[i] = IntPtr.Zero;
                c.LocalRows[i] = IntPtr.Zero;
                if (views != null) views[i] = null;
            }
            c.Count = 0;
            listing++;
            var kept = c.Index < followed.Length ? followed[c.Index] : null;
            if (kept == null) return;
            // Nothing is kept of what it was filled from: the next frame goes through it
            kept.Forget();
            kept.Shown = kept.Listing = kept.Held = -1;
            kept.Changing = kept.Resting = 0;
            kept.Moved = true;
            Array.Clear(kept.RowViews, 0, kept.RowViews.Length);
            kept.RowCount = 0;
            kept.Added.Clear();
            kept.AddedOver = false;
            kept.Wholes = 0;
        }

        // A GameObject shows a match entity from here on: its simulated classes are that entity's. One of this
        // machine's local entities is no Entity, so the classes on its object show none.
        static void Bound(PurrEntity view)
        {
            Binds++;
            host.Moved();
            host.WheelsAt = 0;
            if (view.entity.local) return;
            view.GetComponents(found);
            if (found.Count == 0) return;
            Tell(view);
        }

        // How the classes on an object go with an entity (PurrRunner.ClassesFit)
        static int Fit(PurrRunner runner, UnityEngine.Transform at, int row)
        {
            at.GetComponents(found);
            var fit = found.Count == 0 ? 0 : row < 0 ? 1 : -1;
            for (var i = 0; i < found.Count && fit < 0; i++)
            {
                if (IdentityWeave.Classes.TryGetValue(found[i].GetType(), out var c) && c.Schema >= 0 && runner.RowOf(c.Schema, row) >= 0) fit = 1;
            }
            found.Clear();
            return fit;
        }

        // Each class in `found` (the ones on `view`'s GameObject) is told the entity and which classes are beside
        // it, and listed where the frame goes through its class. One whose [Local] fields plain C# wrote before it
        // showed an entity (its Awake, say) has them sent now that there is one to write them to.
        static void Tell(PurrEntity view)
        {
            listing++;
            var entity = new Entity(view.entity.birth, view.entity.lineage);
            var beside = found.ToArray();
            view.Identities = beside;
            for (var i = 0; i < beside.Length; i++)
            {
                var one = beside[i];
                if (one.view == null && one.wrote != 0) IdentityWeave.Pending.Add(one);
                one.shown = entity;
                one.view = view;
                one.beside = beside;
                List(one, view);
                ToldSwitched(one);
                PurrShown.Told(one); // Its lines kept true run once its fields are stored
            }
            found.Clear();
            Binds++; // What was found of a class before these were told is found again
            host.Moved();
        }

        // Lists an instance where the frame goes through its class, and through each class above its own (a
        // Harvester among the Units), where it isn't already
        static void List(SimulatedIdentity one, PurrEntity view)
        {
            if (!IdentityWeave.Classes.TryGetValue(one.GetType(), out var c)) return;
            if (c.Watched && one.listed == null)
            {
                one.slot = Add(c, one, view);
                one.listed = c;
            }
            var above = c.Above;
            if (above.Length == 0) return;
            if (one.above == null || one.above.Length != above.Length)
            {
                one.above = new int[above.Length];
                for (var k = 0; k < above.Length; k++) one.above[k] = -1;
            }
            for (var k = 0; k < above.Length; k++)
            {
                if (above[k].Watched && one.above[k] < 0) one.above[k] = Add(above[k], one, view);
            }
        }

        // `one` at the end of `c`'s list: where that is
        static int Add(IdentityClass c, SimulatedIdentity one, PurrEntity view)
        {
            var kept = followed[c.Index];
            var slot = c.Count;
            c.Room(slot + 1);
            var room = c.Shown.Length;
            if (kept.Views.Length < room)
            {
                Array.Resize(ref kept.Views, room);
                Array.Resize(ref kept.Here, room);
            }
            c.Shown[slot] = one;
            c.Rows[slot] = IntPtr.Zero;
            c.LocalRows[slot] = IntPtr.Zero;
            kept.Views[slot] = view;
            // As it is on the object: there, unless the entity it last showed had lost it
            kept.Here[slot] = !one.lost;
            c.Count = slot + 1;
            kept.Moved = true;
            // A few are found their rows one by one; a crowd of them is the whole class gone through
            if (kept.Added.Count < 64 + slot / 4) kept.Added.Add(one);
            else kept.AddedOver = true;
            listing++;
            return slot;
        }

        // Where in the list of `c`, among the classes above an instance's own, the instance keeps its place: -1 for
        // its own class and for one that is none of those
        static int AboveAt(SimulatedIdentity one, IdentityClass c)
        {
            if (one.above == null || !IdentityWeave.Classes.TryGetValue(one.GetType(), out var own)) return -1;
            var k = Array.IndexOf(own.Above, c);
            return k < one.above.Length ? k : -1;
        }

        // `one` is in `c`'s list no more. One of that class itself that was off because its entity had lost the
        // component is as its object was made again (`restore`).
        static void Out(SimulatedIdentity one, IdentityClass c, bool restore)
        {
            if (!ReferenceEquals(one.listed, c))
            {
                var k = AboveAt(one, c);
                if (k >= 0) one.above[k] = -1;
                return;
            }
            one.listed = null;
            if (one.lost && restore && one != null)
            {
                one.lost = false;
                one.enabled = !one.off;
            }
        }

        // ...and in it at `slot` from here on
        static void Moved(SimulatedIdentity one, IdentityClass c, int slot)
        {
            if (ReferenceEquals(one.listed, c))
            {
                one.slot = slot;
                return;
            }
            var k = AboveAt(one, c);
            if (k >= 0) one.above[k] = slot;
        }

        // ...and no more: what plain C# wrote of its [Local] fields and wasn't sent was that entity's, and goes with it
        static void Unbound(PurrEntity view)
        {
            host.Moved();
            host.WheelsAt = 0;
            listing++;
            view.Identities = null;
            view.GetComponents(found);
            for (var i = 0; i < found.Count; i++)
            {
                var one = found[i];
                if (one.listed != null) Unlist(one.listed, one.slot, true);
                // After OnDisable, before reuse. Tell can repeat for the same entity as it gains
                // components, and a class with only view-local fields need never have been listed.
                if (IdentityWeave.Classes.TryGetValue(one.GetType(), out var own))
                {
                    own.ClearLocals?.Invoke(one);
                    for (var k = 0; k < own.Above.Length; k++)
                    {
                        var above = own.Above[k];
                        if (one.above != null && k < one.above.Length && one.above[k] >= 0) Unlist(above, one.above[k], true);
                        above.ClearLocals?.Invoke(one);
                    }
                }
                one.shown = default;
                one.view = null;
                one.beside = null;
                one.wrote = 0;
                PurrShown.Untold(one);
                IdentityEvents.Clear(one);
            }
            found.Clear();
            Unsubscribe(view);
        }

        // What plain C# subscribed to on the Purr components of an object that shows its entity no more
        static void Unsubscribe(PurrEntity view)
        {
            for (var i = 0; i < view.LiveCount; i++) IdentityEvents.Clear(view.LiveAt(i));
        }

        // The runner destroys the GameObject that showed an entity, and its classes aren't told (their OnDisable and
        // OnDestroy still know the entity): they are out of their classes' lists from here, as a class's whole pass
        // would find them to be
        static void Destroyed(PurrEntity view)
        {
            host.WheelsAt = 0;
            Unsubscribe(view);
            if (!(view.Identities is SimulatedIdentity[] beside)) return;
            for (var i = 0; i < beside.Length; i++)
            {
                var one = beside[i];
                if (ReferenceEquals(one, null)) continue;
                if (one.above != null && IdentityWeave.Classes.TryGetValue(one.GetType(), out var own))
                {
                    for (var k = 0; k < own.Above.Length && k < one.above.Length; k++)
                    {
                        if (one.above[k] >= 0) Unlist(own.Above[k], one.above[k], false);
                    }
                }
                if (one.listed != null) Unlist(one.listed, one.slot, false);
                IdentityEvents.Clear(one);
            }
        }

        // Takes the instance at `slot` out of its class's list, the last one taking its place. One that was off
        // because its entity had lost the component is as its object was made again (`restore`): it shows no entity
        // now, and the next one may have the component.
        static void Unlist(IdentityClass c, int slot, bool restore)
        {
            var kept = followed[c.Index];
            var shown = c.Shown;
            var last = c.Count - 1;
            var one = shown[slot];
            Out(one, c, restore);
            if (slot != last)
            {
                var moved = shown[last];
                shown[slot] = moved;
                Moved(moved, c, slot);
                kept.Views[slot] = kept.Views[last];
                kept.Here[slot] = kept.Here[last];
                c.Rows[slot] = c.Rows[last];
                c.LocalRows[slot] = c.LocalRows[last];
            }
            shown[last] = null;
            kept.Views[last] = null;
            c.Rows[last] = IntPtr.Zero;
            c.LocalRows[last] = IntPtr.Zero;
            c.Count = last;
            kept.Moved = true;
            listing++;
        }

        // Each frame, once the frame's entities have their GameObjects and before one made this frame wakes: for
        // each class the frame goes through, where each instance's values are in the packet (none where its entity
        // hasn't the component now), then the fields plain C# reads stored from there by the class's own fill. Then
        // what changed is followed: a class whose entity lost its component is switched off and one that has it
        // again switched on, and a class an entity gained that its GameObject hasn't is added to it.
        //
        // A class nothing of which changed since it was last gone through is not gone through (Unchanged).
        //
        // The game's code runs in that last part (OnDisable, OnEnable, a new class's Awake), and what it asks may
        // have the frame's packet written again somewhere else: the rows are then found again, and what was added is
        // filled, in one more round.
        static void Placed(PurrRunner runner)
        {
            host.Moved();
            if (ReferenceEquals(host.Runner, runner))
            {
                if (++wheelsAt == 0) wheelsAt = 1;
                host.WheelsAt = wheelsAt;
            }
            if (!Timed)
            {
                Pass(runner);
                return;
            }
            var started = System.Diagnostics.Stopwatch.GetTimestamp();
            Pass(runner);
            TimedTicks += System.Diagnostics.Stopwatch.GetTimestamp() - started;
            TimedPasses++;
        }

        static int wheelsAt; // The last IdentityHost.WheelsAt that wasn't 0

        // What the package's tests time the frame's pass with: off, a frame tests one bool for it
        internal static bool Timed;
        internal static long TimedTicks;
        internal static int TimedPasses;

        // How many times a frame's pass went through `type`'s instances since they were first listed: it stays
        // where a frame finds nothing of the class changed. -1 for a class the frame doesn't go through at all
        // (the tests)
        internal static int Fills(Type type)
        {
            return IdentityWeave.Classes.TryGetValue(type, out var c) && c.Watched && c.Index < followed.Length
                && followed[c.Index] != null ? followed[c.Index].Fills : -1;
        }

        // ...and the same of one of the classes the frame goes through, for what a frame does only for a class its
        // pass went through (PurrShown: a line kept true is looked for where a field was stored)
        internal static int Fills(IdentityClass c)
        {
            return followed[c.Index].Fills;
        }

        // How many instances the frame goes through, and of how many classes (the tests' report)
        internal static int Listed(out int classes)
        {
            classes = watched.Count;
            var instances = 0;
            for (var w = 0; w < watched.Count; w++) instances += watched[w].Count;
            return instances;
        }

        static void Pass(PurrRunner runner)
        {
            if (runner != host.Runner) return;
            if (IdentityWeave.Version != version) Find(runner);
            FillStatics(runner);
            if (!ReferenceEquals(runner.map, host.MapSeen)) Rebaked(runner);
            FillClasses(runner);
            Switch(runner); // Once their fields are the frame's: an OnEnable reads them
        }

        static void FillClasses(PurrRunner runner)
        {
            if (watched.Count == 0) return;
            for (var round = 0; round < 3; round++)
            {
                var count = System.Math.Min(runner.ShownCount, runner.packet.EntityCount);
                if (count == 0) return;
                var serial = runner.PacketSerial;
                if (slotOf.Length < count) slotOf = new int[System.Math.Max(count, slotOf.Length * 2)];
                gained.Clear();
                for (var w = 0; w < watched.Count; w++) Fill(runner, watched[w], count);
                var changed = false;
                for (var w = 0; w < watched.Count; w++)
                {
                    // One that wasn't gone through has every instance where it was: nothing to switch
                    if (followed[watched[w].Index].Filled) changed |= Follow(watched[w]);
                }
                for (var i = 0; i < gained.Count; i++) Gain(gained[i].Item1, gained[i].Item2);
                if (gained.Count == 0 && (!changed || runner.PacketSerial == serial)) return;
            }
        }

        // How many frames in a row a class's rows are found to be other bytes before it is left uncompared, and for
        // how many frames it then is: a class that changes every frame (a float of the match is blended each
        // frame) pays the comparison and the copy kept of its rows twice in `Resting` frames and not in each, and
        // one that stops changing is found to have within that many. What is kept of a class's rows to compare
        // (Followed.Seen, Places, RowViews) grows as the rows do in the frame the class is next compared, which a
        // rest puts up to `Resting` frames after the frame that brought the rows: the tests wait a rest out before
        // they count what a frame makes (internal for them).
        internal const int Restless = 4, Resting = 30;

        // Whether nothing `c` shows changed since it was last gone through, so this frame needn't: every one of
        //
        // - its rows' values in the packet, byte for byte (a reference's entity among them), for a class with a
        //   field stored, and its local fields' section where one of those is stored;
        // - for a class that stores a text or a list, the packet's texts and lists, byte for byte (TextsSerial);
        // - which entities have the component, in order, each shown by the object that showed it: the rows'
        //   entities byte for byte with no object anywhere having started or stopped showing one
        //   (PurrRunner.ShownSerial), or else each row's object looked at (Same);
        // - which of its instances are listed (`Moved`);
        // - for a class that stores a reference to another entity's class, which is answered from the object
        //   showing that entity and what is on it: every object's, not its own alone (ShownSerial and `listing`);
        //   and the same for one that stores a local field, whose rows are found by the entities' places;
        // - and nothing plain C# wrote of its [Local] fields was sent or waits (Send forgets what was kept).
        //
        // The packet's bytes are compared with a copy kept of the last ones the class was gone through with, by the
        // machine's own compare. What plain C# itself did to a field or a list the simulation writes is not looked
        // at: it stands until the simulation's own values of the class next change, where it stood until the next
        // frame.
        //
        // `rowwise`: something did change, and what the class was last gone through with is kept whole, so the
        // rows that changed can be told from it (Rowwise). What was kept is then left as it was for that pass to
        // read, and kept anew after it.
        static bool Unchanged(PurrRunner runner, IdentityClass c, Followed kept, int n, int count, uint stride, uint* entities, byte* values, out bool rowwise)
        {
            rowwise = false;
            var still = kept.Shown == runner.ShownSerial;
            kept.Shown = runner.ShownSerial;
            var same = c.FillsOthers ? still && kept.Listing == listing : c.FillsLocal ? still && !kept.Moved : !kept.Moved;
            // The section the class was last gone through with, by the packet's word
            var stamp = runner.packet.Stamp((uint)c.Schema);
            var stamped = stamp != 0 && stamp == kept.Stamp;
            if (kept.Resting > 0)
            {
                // Nothing is compared, and nothing need be: a frame between two ticks has the last one's rows
                if (stamped && same && still && !c.FillsLocal && !c.FillsOthers && !c.FillsHeld) return true;
                kept.Resting--;
                kept.Forget();
                kept.Held = -1;
                kept.Stamp = stamp;
                return false;
            }
            var compared = kept.SeenSize >= 0;
            // A class none of whose fields is stored (one plain code runs, asks for or refers to) is gone through
            // for which entities have it alone: its values are whatever they are
            var seenSize = c.Filling == 0 ? 0 : (long)n * stride;
            // Row by row only for a class whose rows say all it stores: a local field's row is found by the entities'
            // places, and a reference is answered from every object's classes
            var rows = FillsRows && compared && !c.FillsLocal && !c.FillsOthers && !kept.AddedOver
                && kept.SeenSize == (c.Filling == 0 ? 0 : (long)kept.RowCount * c.Size) && kept.PlacesSize == (long)kept.RowCount * 4;
            var seen = stamped || Is(kept.Seen, kept.SeenSize, values, seenSize);
            var alike = seen;
            if (c.FillsLocal)
            {
                var locals = runner.packet.Rows((uint)c.Local, out var localStride, out var localEntities, out var localValues, true);
                var localSize = locals == 0 ? 0 : (localValues - (byte*)localEntities) + (long)locals * localStride;
                alike &= Kept(ref kept.SeenLocal, ref kept.SeenLocalSize, (byte*)localEntities, localSize);
            }
            var placed = stamped || Is(kept.Places, kept.PlacesSize, (byte*)entities, (long)n * 4);
            kept.Stamp = stamp; // Whichever way it goes from here (Forget says none again)
            if (!still || !placed || kept.Moved) kept.RowBase = IntPtr.Zero;
            if (c.FillsHeld)
            {
                // Looked at where the rest says nothing changed, and where the rows that did are to be told: a class
                // gone through whole without is gone through once more, the next frame, with them looked at
                if ((alike && same) || rows)
                {
                    var now = runner.TextsSerial();
                    var held = kept.Held == now;
                    kept.Held = now;
                    alike &= held;
                    rows &= held; // Other texts and lists: any row's may be others
                }
                else kept.Held = -1;
            }
            if (alike) kept.Changing = 0;
            // (a class gone through row by row is counted by how many of its rows changed: Fill)
            else if (!rows && compared && ++kept.Changing >= Restless)
            {
                kept.Resting = Resting;
                kept.Changing = Restless - 1; // Found changed once more when it is compared again, it rests again
            }
            // An entity was made or destroyed somewhere, or moved in the packet: nothing to a class whose every
            // row is still shown by the object that showed it (Same)
            if (same && alike && ((placed && still) || (compared && !c.FillsOthers && !c.FillsLocal && Same(runner, kept, n, count, entities))))
            {
                if (!placed) Keep(ref kept.Places, ref kept.PlacesSize, (byte*)entities, (long)n * 4);
                return true;
            }
            rowwise = rows;
            if (rows) return false;
            if (!seen) Keep(ref kept.Seen, ref kept.SeenSize, values, seenSize);
            if (!placed) Keep(ref kept.Places, ref kept.PlacesSize, (byte*)entities, (long)n * 4);
            return false;
        }

        // Off for the tests' measure to hold a pass by the rows that changed against the whole one
        internal static bool FillsRows = true;
        internal static bool ReuseRows = true;
        internal static int ReusedFills;
        internal static bool MatchSlots = true;
        internal static int MatchedFills, MatchFallbacks;

        // Whether each of the `n` rows is of an entity the object that showed that row's last time shows
        static bool Same(PurrRunner runner, Followed kept, int n, int count, uint* entities)
        {
            if (n != kept.RowCount) return false;
            var was = kept.RowViews;
            var byRow = runner.ByRow;
            for (var r = 0; r < n; r++)
            {
                var e = entities[r];
                if (!ReferenceEquals(e < (uint)count ? byRow[e] : null, was[r])) return false;
            }
            return true;
        }

        // Whether the `size` bytes at `from` are the ones kept, which they are from here on. More than two gigabytes
        // are never kept.
        static bool Kept(ref byte[] kept, ref int keptSize, byte* from, long size)
        {
            if (Is(kept, keptSize, from, size)) return true;
            Keep(ref kept, ref keptSize, from, size);
            return false;
        }

        // ...whether they are, with nothing kept
        static bool Is(byte[] kept, int keptSize, byte* from, long size)
        {
            if (size != keptSize) return false;
            if (size == 0) return true;
            fixed (byte* had = kept) return UnsafeUtility.MemCmp(had, from, size) == 0;
        }

        // ...and kept, whatever was
        static void Keep(ref byte[] kept, ref int keptSize, byte* from, long size)
        {
            if (size > int.MaxValue)
            {
                keptSize = -1;
                return;
            }
            if (kept.Length < size) kept = new byte[System.Math.Max((int)size, (int)System.Math.Min(int.MaxValue, kept.Length * 2L))];
            if (size > 0)
            {
                fixed (byte* had = kept) UnsafeUtility.MemCpy(had, from, size);
            }
            keptSize = (int)size;
        }

        // The same rows in the same order, somewhere else in memory: another class's grew before them in the packet, or
        // separateThread, whose packets take turns in two buffers. Every slot's row moved by as much.
        static void Rebase(IdentityClass c, Followed kept, IntPtr values)
        {
            if (kept.RowBase == IntPtr.Zero || kept.RowBase == values) return;
            var by = (long)values - (long)kept.RowBase;
            var rows = c.Rows;
            for (var i = 0; i < c.Count; i++)
            {
                if (rows[i] != IntPtr.Zero) rows[i] = (IntPtr)((long)rows[i] + by);
            }
            kept.RowBase = values;
        }

        static void Fill(PurrRunner runner, IdentityClass c, int count)
        {
            var kept = followed[c.Index];
            kept.Filled = false;
            // Asked for, and not in the packet in hand: the next one has it, and nothing is known of the class now
            if (!runner.InPacket(c.Schema)) return;
            var n = runner.packet.Rows((uint)c.Schema, out var stride, out var entities, out var values);
            if (n > 0 && stride != (uint)c.Size) return;
            if (Unchanged(runner, c, kept, n, count, stride, entities, values, out var rowwise)) return;
            Rebase(c, kept, (IntPtr)values);
            if (rowwise)
            {
                // A class found to have changed all over is gone through whole the next few times it changes,
                // with nothing tried
                var went = kept.Wholes > 0 ? 0 : Rowwise(runner, c, kept, n, count, entities, values);
                if (kept.Wholes > 0) kept.Wholes--;
                else if (went == 0) kept.Wholes = 4;
                Keep(ref kept.Seen, ref kept.SeenSize, values, c.Filling == 0 ? 0 : (long)n * stride);
                if (kept.RowBase == IntPtr.Zero) Keep(ref kept.Places, ref kept.PlacesSize, (byte*)entities, (long)n * 4);
                if (went != 0)
                {
                    kept.Changing = 0;
                    // An object gained the class: whatever comes of it (Gain), the class is gone through whole next
                    if (went == 2) kept.Forget();
                    return;
                }
                // Most of its rows changed: gone through whole, and left uncompared for a while where that goes on
                if (++kept.Changing >= Restless)
                {
                    kept.Resting = Resting;
                    kept.Changing = Restless - 1;
                }
            }
            kept.Filled = true;
            kept.Fills++;
            Stored += c.Count;
            // Rowwise can only refresh the same slots while the packet, views and listing
            // retain their mapping. Reuse the pointers only inside the current live section.
            if (ReuseRows && kept.RowBase != IntPtr.Zero)
            {
                ReusedFills++;
                Fill(c);
                return;
            }
            kept.Added.Clear();
            kept.AddedOver = false;
            var views = kept.Views;
            var rows = c.Rows;
            var slots = slotOf;
            var byRow = runner.ByRow;
            var plain = !c.FillsLocal && !c.FillsOthers && !c.FillsHeld;
            var breaks = -1;
            if (kept.MatchRest > 0) kept.MatchRest--;
            else if (MatchSlots && plain && n >= 64 && n == c.Count)
            {
                breaks = MatchRows(c, kept, byRow, n, count, entities, values, stride);
                if (breaks < 0)
                {
                    MatchFallbacks++;
                    kept.MatchRest = 8;
                }
            }
            if (breaks >= 0) MatchedFills++;
            else
            {
                for (var i = 0; i < c.Count;)
                {
                    var row = views[i].Row;
                    if ((uint)row >= (uint)count)
                    {
                        // Its GameObject went without the runner letting it go (destroyed with its entity, or by a script)
                        Unlist(c, i, false);
                        continue;
                    }
                    slots[row] = i;
                    rows[i] = IntPtr.Zero;
                    i++;
                }
                var listed = (uint)c.Count;
                for (var r = 0; r < n; r++)
                {
                    var e = entities[r];
                    if (e >= (uint)count) continue;
                    var view = byRow[e];
                    if (ReferenceEquals(view, null)) continue;
                    var slot = slots[e];
                    if ((uint)slot < listed && ReferenceEquals(views[slot], view)) rows[slot] = (IntPtr)(values + (long)r * stride);
                    else
                    {
                        gained.Add((c, view));
                        // Whatever comes of it (Gain), the class is gone through again the next frame
                        kept.Forget();
                    }
                }
            }
            // As the lists are now: one taken out above (Unlist) is no change to go through the class again for
            kept.Listing = listing;
            kept.Moved = false;
            // The object each row was stored into, where the rows' bytes are kept to compare the next frame's with
            if (kept.SeenSize >= 0)
            {
                if (kept.RowViews.Length < n) kept.RowViews = new PurrEntity[System.Math.Max(n, kept.RowViews.Length * 2)];
                var was = kept.RowViews;
                if (breaks == 0) Array.Copy(views, was, n);
                else
                {
                    for (var r = 0; r < n; r++)
                    {
                        var e = entities[r];
                        was[r] = e < (uint)count ? byRow[e] : null;
                    }
                }
                for (var r = n; r < kept.RowCount; r++) was[r] = null;
                kept.RowCount = n;
                if (n > 0 && plain)
                    kept.RowBase = (IntPtr)values;
            }
            if (c.FillsLocal) Locals(runner, c, count);
            Fill(c);
        }

        // (an object that is in two fields of a component is one object)
        static void Fill(IdentityClass c)
        {
            var around = PurrAround.Open();
            try { c.Fill(); }
            finally { around?.Close(); }
        }

        static void Fill(IdentityClass c, int[] slots, int count)
        {
            var around = PurrAround.Open();
            try { c.Fill(slots, count); }
            finally { around?.Close(); }
        }

        // A removal can shift a long run by one. Follow consecutive slots and resolve
        // only the first owner after each break. Stop early on scattered lists.
        // Return the number of breaks, or -1 to rebuild normally. With n distinct
        // slots for n rows, no missing component or stale pointer can escape the check.
        static int MatchRows(IdentityClass c, Followed kept, PurrEntity[] byRow, int n, int count,
            uint* entities, byte* values, uint stride)
        {
            var views = kept.Views;
            var rows = c.Rows;
            var breaks = 0;
            var slot = 0;
            var step = 1;
            Array.Clear(rows, 0, n);
            for (var i = 0; i < n; i++, slot += step)
            {
                var e = entities[i];
                if (e >= (uint)count) return -1;
                var view = byRow[e];
                if (ReferenceEquals(view, null)) return -1;
                if ((uint)slot >= (uint)n || !ReferenceEquals(view, views[slot]))
                {
                    if (++breaks > 32) return -1;
                    var previous = slot - step;
                    slot = SlotOn(view, c, kept);
                    if (slot < 0) return -1;
                    // Unlist swaps the last member into a hole. Consecutive drops
                    // can leave the end of the packet in reverse slot order.
                    step = slot == previous - 1 ? -1 : 1;
                }
                if (rows[slot] != IntPtr.Zero) return -1;
                rows[slot] = (IntPtr)(values + (long)i * stride);
            }
            return breaks;
        }

        // How many instances the frames' passes stored the fields of, a whole class's or the changed rows' (the tests)
        internal static long Stored;

        static int[] some = new int[64]; // The slots of the instances a pass by rows stores
        static int someCount;

        // The class's pass for a frame in which a few of its rows are others than it was last gone through with: the
        // frame's rows are walked beside the kept ones, and only an instance whose row's bytes differ, whose entity
        // came to have the component, or that was listed since is found its row and stored; one whose entity has the
        // component no more is left with no row, for Follow to switch off. Every other instance is as the whole pass
        // would leave it: its fields are what its row's bytes said, which they still say.
        //
        // Rows are told to be the same one by the object that shows their entity, in the order the packet has them:
        // where that order is the kept one's, with rows gone from it and come into it, each row is looked at once and
        // no object is. A row found out of its place costs what a row that changed does, so nothing is assumed of
        // the order. 0 where a third of the rows would be stored (the whole pass is the cheaper, and what this one
        // did so far is done again by it); 2 where an object has the component and no instance of the class.
        static int Rowwise(PurrRunner runner, IdentityClass c, Followed kept, int n, int count, uint* entities, byte* values)
        {
            long stride = c.Size;
            var compares = c.Filling != 0;
            var was = kept.RowViews;
            var m = kept.RowCount;
            var byRow = runner.ByRow;
            var views = kept.Views;
            var rows = c.Rows;
            // Given up where a third of the rows looked at so far were to be stored, past the first few: a class
            // whose every row changed is found so within some hundred rows
            var few = System.Math.Max(16, System.Math.Min(256, n / 8));
            var done = 0;
            var gainedAt = gained.Count;
            var ordered = 0;
            var touched = false;
            someCount = 0;
            // Each instance listed since has no row yet, whichever object it is on (one from the pool showed another
            // entity before, whose row may be where this one's is)
            var added = kept.Added;
            for (var a = 0; a < added.Count; a++)
            {
                var one = added[a];
                var slot = SlotOf(one, c);
                if ((uint)slot >= (uint)c.Count || !ReferenceEquals(c.Shown[slot], one)) continue; // Let go since
                var view = views[slot];
                var e = view.Row;
                if ((uint)e >= (uint)count || !ReferenceEquals(byRow[e], view)) continue;
                var r = RowAt(runner, c, entities, n, e, ref ordered);
                rows[slot] = r < 0 ? IntPtr.Zero : (IntPtr)(values + r * stride);
                if (r >= 0) Some(slot);
                touched = true;
            }
            var first = -1; // The first row another object shows than showed it: from there the rows' objects are kept anew
            fixed (byte* seen = kept.Seen)
            {
                int i = 0, j = 0;
                while (i < m && j < n)
                {
                    // A run of rows each shown by the object that showed it: their bytes are compared, a chunk at a time
                    var most = System.Math.Min(m - i, n - j);
                    var run = 0;
                    for (; run < most; run++)
                    {
                        var e = entities[j + run];
                        if (!ReferenceEquals(e < (uint)count ? byRow[e] : null, was[i + run])) break;
                    }
                    for (var k = 0; compares && k < run; k += 16)
                    {
                        var chunk = System.Math.Min(16, run - k);
                        if (UnsafeUtility.MemCmp(seen + (i + k) * stride, values + (j + k) * stride, chunk * stride) == 0) continue;
                        for (var q = k; q < k + chunk; q++)
                        {
                            if (!Differ(seen + (i + q) * stride, values + (j + q) * stride, stride)) continue;
                            if (++done > few && done > (j + q) / 3) return Whole(gainedAt);
                            touched |= Came(runner, c, kept, j + q, count, entities, values);
                        }
                    }
                    i += run;
                    j += run;
                    if (i >= m || j >= n) break;
                    if (first < 0) first = j;
                    if (++done > few && done > j / 3) return Whole(gainedAt);
                    // The kept row's entity has the component no more, or the frame's row is of one that had none;
                    // or both, which is also what a row out of its place looks like
                    var next = entities[j];
                    var now = next < (uint)count ? byRow[next] : null;
                    if (i + 1 < m && !ReferenceEquals(now, null) && ReferenceEquals(was[i + 1], now))
                    {
                        touched |= Left(runner, c, kept, was[i], n, count, entities, values, ref ordered);
                        i++;
                        continue;
                    }
                    var after = j + 1 < n ? entities[j + 1] : uint.MaxValue;
                    if (!ReferenceEquals(was[i], null) && after < (uint)count && ReferenceEquals(byRow[after], was[i]))
                    {
                        touched |= Came(runner, c, kept, j, count, entities, values);
                        j++;
                        continue;
                    }
                    touched |= Left(runner, c, kept, was[i], n, count, entities, values, ref ordered);
                    touched |= Came(runner, c, kept, j, count, entities, values);
                    i++;
                    j++;
                }
                if (first < 0 && (i < m || j < n)) first = j;
                for (; i < m; i++)
                {
                    if (++done > few && done > n / 3) return Whole(gainedAt);
                    touched |= Left(runner, c, kept, was[i], n, count, entities, values, ref ordered);
                }
                for (; j < n; j++)
                {
                    if (++done > few && done > n / 3) return Whole(gainedAt);
                    touched |= Came(runner, c, kept, j, count, entities, values);
                }
            }
            if (first >= 0)
            {
                if (was.Length < n)
                {
                    Array.Resize(ref kept.RowViews, System.Math.Max(n, was.Length * 2));
                    was = kept.RowViews;
                }
                for (var r = first; r < n; r++)
                {
                    var e = entities[r];
                    was[r] = e < (uint)count ? byRow[e] : null;
                }
                for (var r = n; r < m; r++) was[r] = null;
                kept.RowCount = n;
            }
            kept.Listing = listing;
            kept.Moved = false;
            added.Clear();
            var gains = gained.Count > gainedAt;
            if (!touched) return gains ? 2 : 1;
            kept.Filled = true;
            kept.Fills++;
            Stored += someCount;
            if (someCount > 0) Fill(c, some, someCount);
            return gains ? 2 : 1;
        }

        // Whether one row's bytes are others: four at a time here for a row of whole words (a call a row into the
        // machine's compare costs more than the row), and the machine's for any other
        static bool Differ(byte* a, byte* b, long size)
        {
            if ((size & 3) != 0 || size > 64) return UnsafeUtility.MemCmp(a, b, size) != 0;
            for (var at = 0L; at < size; at += 4)
            {
                if (*(uint*)(a + at) != *(uint*)(b + at)) return true;
            }
            return false;
        }

        // More rows changed than a pass by rows is for: what it found gained is found again by the whole pass
        static int Whole(int gainedAt)
        {
            gained.RemoveRange(gainedAt, gained.Count - gainedAt);
            return 0;
        }

        static void Some(int slot)
        {
            if (someCount == some.Length) Array.Resize(ref some, some.Length * 2);
            some[someCount++] = slot;
        }

        // The frame's row `r` is to be stored: into the instance of the class on the object showing its entity, or
        // that object gained the class. False for a row no object shows.
        static bool Came(PurrRunner runner, IdentityClass c, Followed kept, int r, int count, uint* entities, byte* values)
        {
            var e = entities[r];
            if (e >= (uint)count) return false;
            var view = runner.ByRow[e];
            if (ReferenceEquals(view, null)) return false;
            var slot = SlotOn(view, c, kept);
            if (slot < 0)
            {
                gained.Add((c, view));
                return true;
            }
            c.Rows[slot] = (IntPtr)(values + (long)r * c.Size);
            Some(slot);
            return true;
        }

        // The object `view` showed a row that isn't where it was: its entity has the component no more (its
        // instance is left with no row), or the row is elsewhere (stored from there). Nothing for an object that
        // shows no entity now: its classes went out of their lists as it was let go.
        static bool Left(PurrRunner runner, IdentityClass c, Followed kept, PurrEntity view, int n, int count, uint* entities, byte* values, ref int ordered)
        {
            if (ReferenceEquals(view, null)) return false;
            var e = view.Row;
            if ((uint)e >= (uint)count || !ReferenceEquals(runner.ByRow[e], view)) return false;
            var slot = SlotOn(view, c, kept);
            if (slot < 0) return false;
            var r = RowAt(runner, c, entities, n, e, ref ordered);
            c.Rows[slot] = r < 0 ? IntPtr.Zero : (IntPtr)(values + (long)r * c.Size);
            if (r >= 0) Some(slot);
            return true;
        }

        // Where `one` is in `c`'s list, as its own class or as one above its own: -1 for neither
        static int SlotOf(SimulatedIdentity one, IdentityClass c)
        {
            if (ReferenceEquals(one.listed, c)) return one.slot;
            var k = AboveAt(one, c);
            return k >= 0 ? one.above[k] : -1;
        }

        // ...and where the instance of `c` on the object `view` is: -1 for an object with none listed
        static int SlotOn(PurrEntity view, IdentityClass c, Followed kept)
        {
            if (!(view.Identities is SimulatedIdentity[] beside)) return -1;
            for (var pass = 0; pass < 2; pass++)
            {
                for (var b = 0; b < beside.Length; b++)
                {
                    var one = beside[b];
                    var slot = pass == 0 ? (ReferenceEquals(one.listed, c) ? one.slot : -1) : SlotOf(one, c);
                    if ((uint)slot < (uint)c.Count && ReferenceEquals(kept.Views[slot], view)) return slot;
                }
            }
            return -1;
        }

        // Which of the class's `n` rows is the packet's entity `e`'s, -1 for none: searched where the rows are in
        // the entities' order, which is looked at once a pass (`ordered`: 0 until then), and else asked of the runner
        static int RowAt(PurrRunner runner, IdentityClass c, uint* entities, int n, int e, ref int ordered)
        {
            if (ordered == 0)
            {
                ordered = 1;
                for (var r = 1; r < n; r++)
                {
                    if (entities[r] > entities[r - 1]) continue;
                    ordered = -1;
                    break;
                }
            }
            if (ordered < 0) return runner.RowIn(c.Schema, e);
            int low = 0, high = n - 1;
            while (low <= high)
            {
                var middle = (low + high) >> 1;
                var at = entities[middle];
                if (at == (uint)e) return middle;
                if (at < (uint)e) low = middle + 1;
                else high = middle - 1;
            }
            return -1;
        }

        // ...and where each one's local fields are, for a class one of whose [Local] fields plain C# reads: none for
        // an entity with none in the packet, and none for an instance plain C# wrote since the last were sent, whose
        // own values stand until the simulation has them (the fill stores a local field only where its row is).
        // After Fill's own pass, whose `slotOf` this reads.
        static void Locals(PurrRunner runner, IdentityClass c, int count)
        {
            var local = c.LocalRows;
            var listed = (uint)c.Count;
            for (var i = 0; i < c.Count; i++) local[i] = IntPtr.Zero;
            var n = runner.packet.Rows((uint)c.Local, out var stride, out var entities, out var values, true);
            if (n == 0 || stride != (uint)c.LocalSize) return;
            var views = followed[c.Index].Views;
            var shown = c.Shown;
            var slots = slotOf;
            var byRow = runner.ByRow;
            for (var r = 0; r < n; r++)
            {
                var e = entities[r];
                if (e >= (uint)count) continue;
                var slot = slots[e];
                if ((uint)slot >= listed || !ReferenceEquals(views[slot], byRow[e]) || shown[slot].wrote != 0) continue;
                local[slot] = (IntPtr)(values + (long)r * stride);
            }
        }

        // Each frame before the game's own (PurrRunner.BeforeFrame): the [Local] fields plain C# wrote since the last
        // one are written into their entities' local fields, so the frame's views and the lowered code of its
        // [View] methods run with them. Each written object's fields go as one write of its component's local part,
        // starting from what the packet in hand has of it, so a field nothing wrote stays as the game has it.
        //
        // A frame nothing wrote in tests one count. A written object costs its class's own put (the fields its bits
        // name, each a store) and one call into the game; nothing is made.
        static void Send(PurrRunner runner)
        {
            var pending = IdentityWeave.Pending;
            if (pending.Count == 0) return;
            if (runner != host.Runner) return;
            if (IdentityWeave.Version != version) Find(runner);
            var fresh = false;
            var kept = 0;
            for (var i = 0; i < pending.Count; i++)
            {
                var one = pending[i];
                // Destroyed, or let go since it was written (Unbound): nothing of it to send
                if (one == null || one.wrote == 0) continue;
                // On an object that shows no entity yet (a scene's, written in its Awake): out of the list with what
                // was written kept, and in it again as the object is told its entity (Tell)
                var view = one.view as PurrEntity;
                if (ReferenceEquals(view, null)) continue;
                // Its own class and each above it: an object's [Local] fields are numbered one class after another,
                // the topmost's first (the post-processor's LocalBit), so each class's put takes the bits that are its
                IdentityWeave.Classes.TryGetValue(one.GetType(), out var c);
                // An entity that hasn't the component now, which has no local fields of it to write
                if (c == null || one.lost)
                {
                    one.wrote = 0;
                    continue;
                }
                // What it wrote stands in its fields, sent or not: its classes are gone through this frame whatever
                // the packet says, so the simulation's answer is stored over them as it was (Unchanged). A class the
                // running game hasn't, or has otherwise than C#, which Resolve said, is not Written.
                var written = false;
                for (var k = -1; k < c.Above.Length; k++)
                {
                    var of = k < 0 ? c : c.Above[k];
                    if (of.Index < followed.Length) followed[of.Index]?.Forget();
                    written |= of.Written;
                }
                if (!written)
                {
                    one.wrote = 0;
                    continue;
                }
                // The component was asked of the match and the packet in hand was written before: the next has it
                if (!Ready(runner, c, view))
                {
                    pending[kept++] = one;
                    continue;
                }
                if (!fresh)
                {
                    // Once: what a script's own Set wrote since the packet was is in what these start from
                    fresh = true;
                    runner.LocalFresh();
                    if (!Ready(runner, c, view))
                    {
                        pending[kept++] = one;
                        continue;
                    }
                }
                var wrote = one.wrote;
                one.wrote = 0;
                for (var k = -1; k < c.Above.Length; k++)
                {
                    var of = k < 0 ? c : c.Above[k];
                    if (!of.Written || !runner.HasRow(of.Schema, view.Row)) continue;
                    var bytes = runner.LocalBegin(of.Local, view.Row);
                    if (bytes == null) continue;
                    of.Put(one, (IntPtr)bytes, wrote);
                    if (runner.LocalSend(of.Local, view.entity.birth, view.entity.lineage) || refused) continue;
                    refused = true;
                    host.Say($"Purr: {of.Type.FullName}'s [Local] fields weren't set on {one.name}: {runner.Refused()}", one);
                }
            }
            pending.RemoveRange(kept, pending.Count - kept);
        }

        // Whether the packet in hand has `view`'s entity and the component of each of `c`'s classes plain C# writes
        static bool Ready(PurrRunner runner, IdentityClass c, PurrEntity view)
        {
            if ((uint)view.Row >= (uint)runner.packet.EntityCount) return false;
            for (var k = -1; k < c.Above.Length; k++)
            {
                var of = k < 0 ? c : c.Above[k];
                if (of.Written && !runner.InPacket(of.Schema)) return false;
            }
            return true;
        }

        static bool refused; // Said once a game

        // Switches each instance whose entity lost or regained the component since it was last looked at. True where
        // one was: the game's own code ran.
        static bool Follow(IdentityClass c)
        {
            var kept = followed[c.Index];
            var changed = false;
            for (var i = 0; i < c.Count; i++)
            {
                var has = c.Rows[i] != IntPtr.Zero;
                if (has == kept.Here[i]) continue;
                kept.Here[i] = has;
                var one = c.Shown[i];
                // An instance listed here as a class above its own (a Harvester among the Units) is switched by its
                // own class's list: the entity that has its own class has this one too
                if (!ReferenceEquals(one.listed, c)) continue;
                one.lost = !has;
                host.Moved();
                one.enabled = has && !one.off; // The game's own code runs here: what it lets go is out of the list by the next look
                changed = true;
            }
            // A reference to one of these is null or the object from here on: every class is gone through again
            if (changed) listing++;
            return changed;
        }

        // The entity `view` shows has the component of class `c`, and no instance of it on its GameObject is listed:
        // one the game's own code added is taken as it is, and else the class is added. Told its entity as Unity
        // makes it (SimulatedIdentity's constructor), so its Awake and OnEnable know it; on an object still asleep
        // those run as it wakes, after its fields are stored.
        //
        // An entity that gained a class under another gained both, and its object is one instance of the one under:
        // that is the class added, whichever of the two the frame found first (Deepest).
        static void Gain(IdentityClass c, PurrEntity view)
        {
            if (view == null || view.runner == null || view.Row < 0 || view.entity.local) return;
            c = Deepest(c, view);
            var had = view.GetComponent(c.Type) as SimulatedIdentity;
            if (had != null && had.listed != null) return;
            if (had == null)
            {
                IdentityHost.AddingType = c.Type;
                IdentityHost.AddingEntity = new Entity(view.entity.birth, view.entity.lineage);
                IdentityHost.AddingView = view;
                try
                {
                    had = view.gameObject.AddComponent(c.Type) as SimulatedIdentity;
                }
                finally
                {
                    IdentityHost.AddingType = null;
                    IdentityHost.AddingView = null;
                }
                if (had == null) return;
            }
            // With whatever Unity added beside it (a class it requires)
            view.GetComponents(found);
            Tell(view);
        }

        // Of `c` and the classes under it the assemblies said, the deepest whose component the entity `view` shows
        // has: `c` where none under it is
        static IdentityClass Deepest(IdentityClass c, PurrEntity view)
        {
            var best = c;
            foreach (var d in IdentityWeave.All)
            {
                if (d.Schema < 0 || d.Above.Length <= best.Above.Length || Array.IndexOf(d.Above, c) < 0) continue;
                if (view.runner.RowOf(d.Schema, view.Row) >= 0) best = d;
            }
            return best;
        }
    }
}
