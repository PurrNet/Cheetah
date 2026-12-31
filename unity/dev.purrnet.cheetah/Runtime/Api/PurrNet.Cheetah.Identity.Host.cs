// Unity's side of a simulated identity: what the members plain C# may call (Update and Unity's other messages) answer
// from, and what the code the package's post-processor writes into a game's assembly calls (Editor/CodeGen:
// IdentityWeave, public for that code alone). The package's runtime shows an entity through a GameObject and tells
// each identity on it which entity that is (PurrNet.Cheetah.Runtime.CSharp's PurrIdentities, which sees this
// assembly's internals); nothing here references the runtime, and the lowering reads none of it: an identity's own
// fields alone are its component's.

using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah
{
    public abstract partial class SimulatedIdentity
    {
        // (What a pass over many objects asks of each is first: a player keeps a class's fields in this order, so it is
        // beside Unity's own pointer, in the cache line that pass reads anyway)

        // Its entity has lost this component: the class stays on the object, disabled, until the entity has it again
        [NonSerialized] internal bool lost;

        // The simulation turned this script off (`enabled = false`), so Unity's is disabled too, and the pass that
        // last found it so
        [NonSerialized] internal bool off;
        [NonSerialized] internal int offRound;

        // The entity this object shows, none (both words zero) while it shows none: before the match has it, after it
        // is gone, on a prefab's asset and outside Play. Set by the runtime as the entity comes and goes.
        [NonSerialized] internal Entity shown;

        // What the runtime keeps of this object's entity (its PurrEntity), which answers HasComponent: null while it
        // shows none. An object here because this assembly doesn't know the runtime's types.
        [NonSerialized] internal object view;

        // The simulated classes on this object, itself among them, while it shows an entity: what GetComponent<T>()
        // of one answers from (IdentityWeave.Get). One array for the object's classes, made anew when one is added.
        [NonSerialized] internal SimulatedIdentity[] beside;

        // The package's components on this object a [View] or [On<T>, Local] of this class is handed (its PurrRigidbody,
        // PurrWheelCollider or PurrAnimator, say: IdentityWeave.Own), each found once and kept: the object keeps them while
        // the runner shows one entity through it after another
        [NonSerialized] internal global::UnityEngine.Component[] owns;

        // Where it is among its class's instances that show entities (IdentityClass.Shown), for a class the runtime
        // goes through each frame; `listed` is null for any other
        [NonSerialized] internal IdentityClass listed;
        [NonSerialized] internal int slot;

        // ...and among the instances of each class above its own (a Harvester's among the Units: IdentityClass.Above,
        // nearest first), whose fill stores the fields that class declares: -1 where it is in none of that class's.
        // Null for an object whose class is under none the assemblies said.
        [NonSerialized] internal int[] above;

        // The [Local] fields plain C# wrote since they were last sent to the simulation: a bit for each, by its
        // number among its class's local fields (IdentityWeave.Wrote). Zero for an object nothing wrote.
        [NonSerialized] internal ulong wrote;

        // A class with shown lines (PurrNet.Cheetah.Shown.cs), as the runtime found it when it told the object
        // its entity: what its generated part implements, asked once so no frame casts, and where its lines kept
        // true are for this entity (0: it shows none; 1: told, and they run once its fields are first stored; 2: run)
        [NonSerialized] internal IShownOnce once;
        [NonSerialized] internal IShownKept kept;
        [NonSerialized] internal byte shownState;

        // A class the runtime adds to an object that is awake (its entity gained the component) is told its entity
        // here, as Unity makes it: its Awake and OnEnable run inside Unity's AddComponent, before anything can be set
        // on it from outside. The runtime says which class it is adding, on Unity's thread alone.
        protected SimulatedIdentity()
        {
            if (IdentityHost.AddingType == null || IdentityHost.AddingType != GetType()) return;
            IdentityHost.AddingType = null;
            shown = IdentityHost.AddingEntity;
            view = IdentityHost.AddingView;
        }
    }

    // What the running game answers an identity's questions with: one while a game runs, set and taken away by the
    // runtime. Its questions are by the schema's type number, which IdentityType<T> keeps for each type asked, so a
    // call makes nothing and looks nothing up by name.
    internal abstract partial class IdentityHost
    {
        internal static IdentityHost Current;

        // The class the runtime is adding to an awake object, and what it shows (SimulatedIdentity's constructor)
        [ThreadStatic] internal static Type AddingType;
        [ThreadStatic] internal static Entity AddingEntity;
        [ThreadStatic] internal static object AddingView;

        // Moves when the running game's types are numbered anew (another build of the game, another game)
        internal int Generation;

        // Which reading of the frame's packet a PurrWheelCollider keeps what it read by: another each time the frame's
        // entities are placed, and 0, which nothing is kept by, from where the packet or what shows it changes until then
        internal int WheelsAt;

        // The schema's type of the component a C# type is (a simulated class, or a struct that is a component), -1
        // for none of the running game's
        internal abstract int TypeOf(Type type);

        // Whether the entity `view` shows has the component of the schema's type `type` this frame
        internal abstract bool Has(object view, int type);

        // ...and whether `entity` has it, shown through a GameObject or not: false for one the frame hasn't
        internal abstract bool Has(Entity entity, int type);

        // ...and whether the frame has `entity` at all: the match's, as predicted or as confirmed, or this machine's
        internal virtual bool There(Entity entity) => true;

        // The simulated classes on the GameObject that shows `entity` this frame: null where none shows it
        internal abstract SimulatedIdentity[] Beside(Entity entity);

        // A static view can select a body on a GameObject without a SimulatedIdentity.
        internal virtual global::UnityEngine.Component ViewObject(Entity entity, out SimulatedIdentity[] beside)
        {
            beside = Beside(entity);
            return null;
        }

        // The PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrAnimator or character controller on the GameObject that
        // shows `entity` this frame, null where none shows it; and the entity the object of one shows, none where no match has it
        internal virtual T BodyOn<T>(Entity entity) where T : global::UnityEngine.Component => null;
        internal virtual Entity EntityOf(global::UnityEngine.Component body) => default;

        // The player PurrNet has at a place of the match (PurrNet's server for none), and a PurrNet player's place in
        // the match (0 for none): what plain C# reads of a simulated PlayerID, and what it hands the match
        internal abstract PlayerID Player(uint place);
        internal abstract uint Place(PlayerID player);

        // What reads the component `T`, a struct of the game's, from each frame: kept by IdentityValues<T>, so a read
        // asks the host nothing by its type (a generic method of a virtual kind is looked up at each call in a player)
        internal abstract ValueReader<T> ValuesOf<T>() where T : struct;

        // The match's singleton `T` this frame, for a [View] or an [On<T>, Local] that takes one (Identity.Views)
        internal abstract T Single<T>() where T : struct;

        // ...as the server confirmed them, for a plain [View]'s [Verified] values (the frame's confirmed packet): the
        // entity's component `T` (false where the confirmed world hasn't it), the singleton `T`, and the entities of
        // the confirmed world with the component of type `type`, put in `into`
        internal abstract bool FindVerified<T>(Entity entity, ref T value) where T : struct;
        internal abstract T SingleVerified<T>() where T : struct;
        internal abstract void VerifiedRows(int type, List<Entity> into);

        // The running game's type of the event `T`, and its bytes: -1 for one it hasn't. And what reads one from a
        // hearing's bytes in the frame's packet.
        internal abstract int EventOf<T>(out uint size);
        internal abstract HeardReader<T> HeardOf<T>();
        // `shapes`: the schema's shape of each value, for ReadHeld
        internal abstract int ChangedEventOf(string eventName, out uint size, out int[] at, out int[] shapes);
        internal abstract T ReadValue<T>(IntPtr bytes, int offset) where T : struct;
        // An object of a class of the game's, made of what a heard event has of it. Null for none
        internal virtual T ReadHeld<T>(IntPtr bytes, int offset, int shape) where T : class => null;

        // The schema's type named `name` (a component's, a command's), -1 for none; its size in bytes and what it is
        // ("component", "command"...)
        internal abstract int TypeNamed(string name, out int size, out string kind);

        // The type of a component's local fields ([Local]) and its bytes: -1 for a component with none
        internal abstract int LocalOf(int type, out int size);

        // Where the schema's type `type` has its field `field`: its offset, its size and its kind ("int", "float",
        // "bool", "enum", "text", "entity", "plain", "struct", "list"); a struct's own type, and a list of structs' theirs
        // (`of`, -1 for none), a list's element's bytes (`element`), its type as Purr writes it, to be named by (`purr`:
        // List<int>), and what it is and holds (`shape`: its place among the schema's). False for no such field.
        internal abstract bool Field(int type, string field, out int offset, out int size, out string kind, out int of, out int element, out string purr,
            out int shape);

        // The frame's text of the packet's handle `handle`: `had` itself where that is what it says, so a text that
        // doesn't change makes no string
        internal abstract string Text(int handle, string had);

        // What reads the value of the schema's shape `shape` at `offset` as C#'s `type`, for ReadKept: -1 for none
        internal virtual int BindCollection(Type type, int shape, int offset) => -1;
        // `had`: what the field has. `kept`: what the last read stored there, whose objects this one may write over
        internal virtual T ReadKept<T>(IntPtr row, int slot, T had, T kept) => had;

        // The frame's list of the packet's handle `handle`, its elements `size` bytes each: where they are, and how
        // many. Zero and none for an empty one.
        internal abstract IntPtr List(int handle, int size, out int count);

        // The frame's list of the packet's handle `handle` taken into `list` (a List<T> of plain values, `size`
        // bytes each in C# and in the packet) whole: left as it is where it holds those elements already, written
        // over in one move where it doesn't. False, with `list` untouched, where the host can't: it has no room
        // for them (the fill adds them, and the list grows as a List<T> does), or the host doesn't know the
        // runtime's own List<T>.
        internal virtual bool Store(object list, int handle, int size) => false;

        // A command's value begun: `size` bytes, zero, that stay where they are until it is sent. Zero for none.
        internal abstract IntPtr Begin(int size);

        // A text of the command begun: what its field holds
        internal abstract int Hold(string text);

        // An entry of the command writer. The woven loop pins the array while it fills the entry.
        internal abstract byte[] CommandItems(int bytes, out int start, out int handle);

        // Sends the command begun, of the schema's type `type`, to `target` (none: the match). False where the game
        // didn't take it, for what Refused says.
        internal abstract bool Send(int type, Entity target, int size);

        // Why the game didn't take the last command or local fields sent: the same string while it's the same
        internal abstract string Refused();

        // A text of the local fields being written (IdentityClass.Put): what its field holds
        internal abstract int LocalHold(string text);

        // Says what went wrong in the Console, about `about` (a UnityEngine.Object, or null)
        internal abstract void Say(string message, object about);

        // A compiled worker in a match or in the independent queue. A refused start becomes a
        // build error at the call. The same host owns priority changes and cancellation.
        internal virtual bool WorkBegin(IdentityWorker worker) => false;
        internal virtual void WorkGive<P>(IdentityWorker worker, int input, P value) { }
        internal virtual bool WorkStart<T>(IdentityWorker worker, out PurrTask<T> task)
        {
            task = default;
            return false;
        }
        internal virtual void WorkPriority(ulong work, WorkerPriority priority) { }
        internal virtual void WorkEnd(ulong work) { }

        // The match's body of the object `of` (a PurrRigidbody) is on, where that object shows an entity the
        // simulation's physics moves (the Box3D package's Body, as the frame has it): what plain C# reads of the
        // PurrRigidbody. False for any other.
        internal virtual bool Body(global::UnityEngine.Component of, out IdentityBody body)
        {
            body = default;
            return false;
        }

        // ...and the match's 3D joint of the component `joint` (a PurrHingeJoint...), held by `settings` (the package's
        // component of its kind, "Box3D.RevoluteJoint"; null for a PurrConfigurableJoint, whose kind its settings choose):
        // the Box3D package's Joint, its Measured and its two bodies, as the frame has them. False where the match has no
        // such joint (one broken, destroyed, or never joined)
        internal virtual bool Joint3D(global::UnityEngine.Component joint, string settings, out IdentityJoint3D held)
        {
            held = default;
            return false;
        }

#if PURR_UNITY_ANIMATION
        // The match's animator of the object `of` (a PurrAnimator) is on, where that object shows an entity the
        // Animator package plays: `into` filled with its Animated as the frame has it, once a frame. False for any other.
        internal virtual bool Animated(global::UnityEngine.Component of, IdentityAnimated into) => false;
#endif

        // ...and the match's 2D body (the Box2D package's Body) of the object `of` (a PurrRigidbody2D) is on: what plain
        // C# reads of the PurrRigidbody2D. False for any other.
        internal virtual bool Body2D(global::UnityEngine.Component of, out IdentityBody2D body)
        {
            body = default;
            return false;
        }

        // ...and the match's 2D joint of the component `joint` (a PurrHingeJoint2D...), held by `settings` (the
        // package's component of its kind, "Box2D.RevoluteJoint"; of a distance joint, `sprung` 1 for a spring's, 0
        // for a DistanceJoint2D's, -1 for any other kind): the Box2D package's Joint and its two bodies, as the frame
        // has them. False where the match has no such joint (one broken, destroyed, or never joined)
        internal virtual bool Joint2D(global::UnityEngine.Component joint, string settings, int sprung, out IdentityJoint2D held)
        {
            held = default;
            return false;
        }

        // Whether the object `of` is on shows an entity of the running game this frame: what a write from plain C# to
        // one of the package's physics components (PurrRigidbody2D, a PurrHingeJoint) is left undone for (PurrKept)
        internal virtual bool Shows(global::UnityEngine.Component of) => false;

        // Moves as the build's data rows may be other assets (another map of the build's): what IdentityRows<T> keeps
        // of a class is asked again
        internal int Baked;

        // The assets of the game's ScriptableObject class `type` the build baked as the rows of its data type, by the
        // rows' numbers: the first, 0, is none (null), and an asset the running program can't load is null. Null
        // where the build has no row of the class. Asked once a class for each `Baked`.
        internal virtual global::UnityEngine.Object[] Assets(Type type) => null;

        // The match player place (1 and up, 0 when unowned) of the entity `view` shows, and this machine's local
        // player place in the match (0 when none).
        internal virtual uint OwnerPlace(object view) => 0;
        internal virtual uint LocalPlace() => 0;

        // An instance of a simulated class that this machine's player owns, or any where they own none; null for none
        // shown. What a class's fields hold of this machine's is read off it (ActionSampling)
        internal virtual SimulatedIdentity Mine(Type type) => null;

        // Every instance of a simulated class whose GameObject shows an entity, in any order, kept while no other comes
        // to show one: who owns each, and whether it still shows one, is asked of each (Players, SimulatedPlayerIdentity.cs)
        internal virtual SimulatedIdentity[] ShownOf(Type type) => Array.Empty<SimulatedIdentity>();

        // Another number once those, what they show or who owns one can be others; 0 where nothing says (Players)
        internal virtual int ShownAt => 0;

        // ...the place of `entity`'s owner, shown through a GameObject or not (0 for none, or an entity the frame hasn't)
        internal virtual uint OwnerPlace(Entity entity) => 0;

        // A singleton written as plain C#'s runner.Set writes it: this machine's whole, a match singleton's [Local] fields
        internal virtual void SetSingle<T>(T value) where T : struct { }

        internal static PlayerID OwnerOf(SimulatedIdentity identity)
        {
            var host = Current;
            if (host == null || identity.view == null) return default;
            var place = host.OwnerPlace(identity.view);
            return place == 0 ? default : host.Player(place);
        }

        internal static bool IsOwnerOf(SimulatedIdentity identity)
        {
            var host = Current;
            if (host == null || identity.view == null) return false;
            var local = host.LocalPlace();
            return local != 0 && host.OwnerPlace(identity.view) == local;
        }

        internal static bool Has<T>(SimulatedIdentity identity)
        {
            var host = Current;
            if (host == null || identity.view == null) return false;
            var type = Numbered<T>(host);
            if (type >= 0) return host.Has(identity.view, type);
            // An interface of the game's simulated classes: whether the entity has a class that implements it
            var implementers = IdentityType<T>.Implementers;
            for (var i = 0; implementers != null && i < implementers.Length; i++)
            {
                if (host.Has(identity.view, implementers[i])) return true;
            }
            return false;
        }

        // ...of an entity by its handle, whether a GameObject shows it or not
        internal static bool Has<T>(IdentityHost host, Entity entity)
        {
            var type = Numbered<T>(host);
            if (type >= 0) return host.Has(entity, type);
            var implementers = IdentityType<T>.Implementers;
            for (var i = 0; implementers != null && i < implementers.Length; i++)
            {
                if (host.Has(entity, implementers[i])) return true;
            }
            return false;
        }

        // The schema's type of `T` in the running game, asked once for each numbering of it and each time the
        // assemblies said more. For an interface, -1, and IdentityType<T>.Implementers has the types of the classes
        // the assemblies said that implement it.
        internal static int Numbered<T>(IdentityHost host)
        {
            if (IdentityType<T>.Host != host || IdentityType<T>.Generation != host.Generation || IdentityType<T>.Version != IdentityWeave.Version)
            {
                IdentityType<T>.Host = host;
                IdentityType<T>.Generation = host.Generation;
                IdentityType<T>.Version = IdentityWeave.Version;
                IdentityType<T>.Index = typeof(T).IsInterface ? -1 : host.TypeOf(typeof(T));
                IdentityType<T>.Implementers = typeof(T).IsInterface ? Implementing(host, typeof(T)) : null;
            }
            return IdentityType<T>.Index;
        }

        // The schema's types of the classes that implement `face`, the topmost alone: a class under one has that
        // one's component too
        static int[] Implementing(IdentityHost host, Type face)
        {
            var found = new List<int>();
            foreach (var c in IdentityWeave.All)
            {
                if (!face.IsAssignableFrom(c.Type) || (c.Type.BaseType != null && face.IsAssignableFrom(c.Type.BaseType) && IdentityWeave.Classes.ContainsKey(c.Type.BaseType))) continue;
                var type = host.TypeOf(c.Type);
                if (type >= 0) found.Add(type);
            }
            return found.ToArray();
        }
    }

    // What the match has of a simulated object's body, as plain C# reads it through its PurrRigidbody (IdentityHost.Body):
    // the Box3D package's Body as the frame has it, in Unity's types
    internal struct IdentityBody
    {
        internal global::UnityEngine.Vector3 Velocity, AngularVelocity, Position, CenterOfMass;
        internal global::UnityEngine.Quaternion Rotation;
        internal bool Kinematic, Gravity, Asleep, AutomaticCenterOfMass, Rewind;
        internal float LinearDamping, AngularDamping, Mass, MaxAngularVelocity; // (negative: the project's)
    }

    // ...and of one of its joints (IdentityHost.Joint3D): the package's Joint, `B` the object's own body and `A` the
    // connected one's (or the joint's own static body, of one to the world), as purr unity bakes it; and its Measured
    // (what it held over the last step, Unity's currentForce and currentTorque) where it has one
    internal struct IdentityJoint3D
    {
        internal IdentityBody A, B;
        internal global::UnityEngine.Vector3 AnchorA, AnchorB, Force, Torque, MeasuredForce, MeasuredTorque;
        internal global::UnityEngine.Quaternion RotationA, RotationB;
        internal bool Enabled, Measured;
    }

    // What the match has of a simulated object's 2D body, as plain C# reads it through its PurrRigidbody2D
    // (IdentityHost.Body2D): the Box2D package's Body as the frame has it. Angles in radians, as the package's
    internal struct IdentityBody2D
    {
        internal global::UnityEngine.Vector2 Position, Velocity;
        internal float Angle, Spin, GravityScale, LinearDamping, AngularDamping;
        internal int Type; // Box2D.BodyType: Static, Kinematic, Dynamic
        internal bool Asleep, Paused, Rewind;
    }

    // ...and of one of its 2D joints (IdentityHost.Joint2D): the package's Joint, and the bodies it holds, `A` the
    // object's own and `B` the connected one's (or the joint's own static body, of one to the world)
    internal struct IdentityJoint2D
    {
        internal IdentityBody2D A, B;
        internal global::UnityEngine.Vector2 AnchorA, AnchorB, Force;
        internal float AngleA, AngleB, Torque;
        internal bool Enabled;
    }

    // The assets of a ScriptableObject class of the game's that are rows of its data type, as the host last gave them:
    // an asset by its row's number, and a row's number by its asset. Made once a class for each build's map, so a
    // frame looks nothing up by name.
    internal static class IdentityRows<T> where T : global::UnityEngine.Object
    {
        static IdentityHost host;
        static int baked;
        static T[] assets = Array.Empty<T>();
        static readonly Dictionary<T, int> numbers = new Dictionary<T, int>();
        internal static bool SaidUnknown; // An asset of no row was handed to the simulation, and that was said

        internal static T[] Of(IdentityHost current)
        {
            if (host != current || baked != current.Baked) Load(current);
            return assets;
        }

        internal static bool Number(IdentityHost current, T asset, out int number)
        {
            if (host != current || baked != current.Baked) Load(current);
            return numbers.TryGetValue(asset, out number);
        }

        static void Load(IdentityHost current)
        {
            host = current;
            baked = current.Baked;
            SaidUnknown = false;
            numbers.Clear();
            var found = current.Assets(typeof(T));
            assets = found == null ? Array.Empty<T>() : new T[found.Length];
            for (var i = 1; i < assets.Length; i++)
            {
                assets[i] = found[i] as T;
                if (!ReferenceEquals(assets[i], null)) numbers[assets[i]] = i;
            }
        }
    }

    // The schema's type number of `T`, as the host last gave it, and an interface's implementers'
    internal static class IdentityType<T>
    {
        internal static IdentityHost Host;
        internal static int Generation, Version = -1;
        internal static int Index = -1;
        internal static int[] Implementers;
    }

    // What the post-processor found of one simulated class, said once as its assembly loads (IdentityWeave.Class), and
    // where the running game has it. The runtime goes each frame through the classes that are `Watched`: their
    // instances showing entities are in `Shown`, and `Rows` has where each one's values are in the frame's packet.
    internal abstract class IdentityClass
    {
        internal Type Type;
        internal int Index;        // Where it is in IdentityWeave.All, for what the runtime keeps beside it
        internal string Component; // The component's name in the schema
        // The values plain C# can be shown, by their names in the schema (a struct's fields each by its own:
        // `stats.speed`): the first `Read` are the ones the class's own assembly reads in plain code, which `exact`
        // stores; `any` stores those of all of them `At` has
        internal string[] Fields;
        internal int[] Sizes;      // Each one's bytes in C# (a list's: each element's)
        internal int[] Kinds;      // IdentityWeave.AsBytes, AsWhole, AsText, AsReference or AsRow, with AsList and InLocal
        internal int Read;
        internal bool Plain;       // The class has plain code of its own (Update...), which runs while its entity has it

        // The values of its [Local] fields plain C# can send to the simulation (IdentityWeave.Locals): null for a
        // class with none. Which of them a call sends is the class's own code's to know (`wrote`'s bits).
        internal Action<SimulatedIdentity> ClearLocals;
        internal string[] Sent;
        internal int[] SentSizes, SentKinds;

        // Of the running game
        internal int Schema = -1;  // The component's type, -1 where the game has none of that name
        internal int Size;         // ...and its bytes
        internal int Local = -1;   // The type of its local fields, -1 for a component with none
        internal int LocalSize;
        internal int[] At;         // Where each value is in its row (an enum: with its width above; a list: with its element's bytes above); -1 for one not stored
        internal int[] SentAt;     // Where each sent value goes among the local fields; -1 for one the game has otherwise
        internal int Filling;      // 0: no field is stored; 1: `exact` runs; 2: `any` does
        internal bool FillsLocal;  // A stored value is a local field's: the runtime finds LocalRows each frame
        internal bool FillsHeld;   // A stored value is a text or a list: what the packet holds of those is read to store it
        internal bool FillsOthers; // A stored value is a reference to another entity's class: answered from which object shows that entity
        internal bool Asked;       // Plain code asks for the class, a class above it or an interface it implements (GetComponent<T>(), TryGetComponent, a reference read)
        internal bool Written;     // Plain code writes a [Local] field of it, and the running game takes it

        // The classes the assemblies said that its class is under, nearest first (a Harvester's Unit), and whether
        // one of them is gone through each frame: its instances are then in that one's list too, and the fill of
        // each class stores the fields it declares, while this one follows whether the entity has the instance's
        // own class (Relate). An instance shows the entity as its own class: where raw .purr code removes that and
        // keeps one above (`e.Remove(Harvester)`), the object is off, as for any class lost.
        internal IdentityClass[] Above = Array.Empty<IdentityClass>();
        internal bool Below;

        // The class's instances that show entities, where the runtime goes through them: Watched. `Rows` is where
        // each one's component is in the frame's packet, and `LocalRows` where its local fields are, for a class
        // one of whose is stored: zero for an instance whose entity has none this frame. `Shown` is the class's own
        // array (IdentityClass<C>'s), a field, since every loop over the instances reads it at each of them.
        internal SimulatedIdentity[] Shown = Array.Empty<SimulatedIdentity>();
        internal IntPtr[] Rows = new IntPtr[8];
        internal IntPtr[] LocalRows = new IntPtr[8];
        internal int Count;

        internal bool Watched => Schema >= 0 && (Filling != 0 || Plain || Asked || Below);

        // ...as the class itself asks it, with nothing of the classes above
        bool WatchedItself => Schema >= 0 && (Filling != 0 || Plain || Asked);

        // Each class's Above and Below, once every class is resolved: as a game starts, as another build of it comes
        // in, and as an assembly said more
        internal static void Relate(List<IdentityClass> all, Dictionary<Type, IdentityClass> byType)
        {
            var above = new List<IdentityClass>();
            foreach (var c in all)
            {
                above.Clear();
                var depth = 0;
                for (var t = c.Type.BaseType; t != null && depth < 64; t = t.BaseType, depth++)
                {
                    if (byType.TryGetValue(t, out var found)) above.Add(found);
                }
                c.Above = above.Count == 0 ? Array.Empty<IdentityClass>() : above.ToArray();
            }
            foreach (var c in all)
            {
                c.Below = false;
                foreach (var a in c.Above) c.Below |= a.WatchedItself;
            }
        }

        // The component is asked of the match: a class the frame goes through, and one whose local fields plain C#
        // writes, which are written over what the frame has of them
        internal bool Wanted => Watched || (Schema >= 0 && Written);

        internal abstract void Room(int count);
        internal abstract void Fill();

        // ...and the same for the `count` instances at `slots` alone, from their Rows: for a class with no local
        // field stored (a frame's pass by the rows that changed)
        internal abstract void Fill(int[] slots, int count);

        // The [Local] fields of `one` that `wrote` names, written into `bytes`, the entity's local fields as the
        // frame has them
        internal abstract void Put(SimulatedIdentity one, IntPtr bytes, ulong wrote);

        // Finds the class in the running game: its component, each value some plain code reads, and each local field
        // plain code writes. A value the game has otherwise than C# (another size, another kind: a build of the game
        // older than the scripts) is stored nowhere and said once, with every value of its field (a struct half this
        // frame's is no value the match had); the class's other fields are still stored. A row is never read or
        // written past its end.
        internal void Resolve(IdentityHost host, HashSet<(Type, string)> readElsewhere, HashSet<Type> asked, HashSet<Type> written = null)
        {
            Schema = Local = -1;
            Filling = 0;
            FillsLocal = FillsHeld = FillsOthers = Written = Below = false;
            // Asked as itself, as a class above it (GetComponent<Unit>() is answered by a Harvester), or as an
            // interface it implements
            Asked = false;
            foreach (var t in asked) Asked |= t.IsAssignableFrom(Type);
            At ??= new int[Fields.Length];
            for (var i = 0; i < At.Length; i++) At[i] = -1;
            if (Sent != null) SentAt ??= new int[Sent.Length];
            for (var i = 0; SentAt != null && i < SentAt.Length; i++) SentAt[i] = -1;
            var writes = Sent != null && written != null && written.Contains(Type);
            var type = host.TypeNamed(Component, out Size, out var what);
            if (type < 0 || what != "component")
            {
                if (Read > 0 || Plain || Asked || writes)
                    host.Say($"Purr: the running game has no component `{Component}` for {Type.FullName}. Build the game again (see the Console if it fails).", null);
                return;
            }
            Schema = type;
            Local = host.LocalOf(type, out LocalSize);
            Stored(host, readElsewhere);
            if (!writes) return;
            for (var i = 0; i < Sent.Length; i++)
            {
                var why = Place(host, Sent[i], SentSizes[i], SentKinds[i] | IdentityWeave.InLocal, out SentAt[i]);
                if (why == null) continue;
                for (var k = 0; k < SentAt.Length; k++) SentAt[k] = -1;
                host.Say($"Purr: {Type.FullName}.{Sent[i]} {why}, so what plain C# writes in {Type.Name}'s [Local] fields doesn't reach the simulation. Build the game again (see the Console if it fails).", null);
                return;
            }
            Written = true;
        }

        void Stored(IdentityHost host, HashSet<(Type, string)> readElsewhere)
        {
            var more = false;
            var local = false;
            var held = false;
            var others = false;
            var stored = false;
            var saidNoLocal = false;
            HashSet<string> failed = null;
            for (var i = 0; i < Fields.Length; i++)
            {
                var top = Top(Fields[i]);
                var elsewhere = i >= Read && (readElsewhere.Contains((Type, top)) || Through(readElsewhere, top));
                if (i >= Read && !elsewhere) continue;
                if (failed != null && failed.Contains(top))
                {
                    At[i] = -1;
                    continue;
                }
                var why = Place(host, Fields[i], Sizes[i], Kinds[i], out At[i]);
                if (why != null)
                {
                    // That field alone isn't stored, every value of it; the guarded fill skips it
                    (failed ??= new HashSet<string>()).Add(top);
                    for (var k = 0; k < At.Length; k++)
                    {
                        if (Top(Fields[k]) == top) At[k] = -1;
                    }
                    // A game with no local fields at all fails each [Local] one: said of the first
                    var noLocal = (Kinds[i] & IdentityWeave.InLocal) != 0 && Local < 0;
                    if (noLocal && saidNoLocal) continue;
                    saidNoLocal |= noLocal;
                    host.Say($"Purr: {Type.FullName}.{Fields[i]} {why}, so plain C# reads {Type.Name}.{top} as the value it starts with (its other fields are the match's). If the game was built before this script changed, build it again (see the Console if it fails); if this stays, keep what plain C# reads of it in a field of a kind plain C# is shown (numbers, bools, enums, text, vectors, an Entity, a simulated class, lists and structs of those) and report it.", null);
                    continue;
                }
                stored = true;
                more |= elsewhere;
                local |= (Kinds[i] & IdentityWeave.InLocal) != 0;
                held |= IdentityWeave.HoldsEntries(Kinds[i]);
                others |= (Kinds[i] & IdentityWeave.Value) == IdentityWeave.AsReference;
            }
            // With a field that couldn't be placed, the fill that tests each place runs
            Filling = !stored ? 0 : more || failed != null ? 2 : Read > 0 ? 1 : 0;
            FillsLocal = local && Filling != 0;
            FillsHeld = held && Filling != 0;
            FillsOthers = others && Filling != 0;
        }

        // Whether plain code reads `field` through an interface the class implements (`target.Health` of an
        // IDamageable), which the post-processor says of the interface: each class's own `Health` is then stored
        bool Through(HashSet<(Type, string)> readElsewhere, string field)
        {
            foreach (var (of, name) in readElsewhere)
            {
                if (of.IsInterface && name == field && of.IsAssignableFrom(Type)) return true;
            }
            return false;
        }

        // The class's own field a value is of: `stats` for `stats.speed`, `posts` for `posts[].x`
        internal static string Top(string value)
        {
            var end = value.IndexOfAny(TopEnds);
            return end < 0 ? value : value.Substring(0, end);
        }

        static readonly char[] TopEnds = { '.', '[' };

        // Where the running game has the value `name` (a field, or a struct's field by its path) of `bytes` bytes and
        // kind `kinds` in C#: `at`, and null; or why it can't be read or written there
        internal string Place(IdentityHost host, string name, int bytes, int kinds, out int at)
        {
            var local = (kinds & IdentityWeave.InLocal) != 0;
            return Place(host, Component, local ? Local : Schema, local ? LocalSize : Size, name, bytes, kinds, out at);
        }

        internal static string Place(IdentityHost host, string component, int type, int whole, string name, int bytes, int kinds, out int at)
        {
            at = -1;
            if (type < 0) return $"is [Local] in C#, but the running game's `{component}` has no local fields";
            int from = 0, start = 0, offset, size, element, of, shape;
            string kind, purr;
            while (true)
            {
                var dot = name.IndexOf('.', start);
                var part = dot < 0 ? (start == 0 ? name : name.Substring(start)) : name.Substring(start, dot - start);
                // `posts[]`: an element of the list `posts`, whose values are found inside the game's element
                var inList = dot >= 0 && part.EndsWith("[]", StringComparison.Ordinal);
                if (inList) part = part.Substring(0, part.Length - 2);
                if (!host.Field(type, part, out offset, out size, out kind, out of, out element, out purr, out shape))
                    return start == 0 ? $"isn't a field of the running game's `{component}`" : $"has no `{part}` in the running game";
                if (offset < 0 || size <= 0 || size > whole - from || offset > whole - from - size || from + offset >= 1 << 24) return $"is outside the running game's `{component}` ({size} bytes at {from + offset}, of {whole})";
                from += offset;
                if (dot < 0) break;
                if (inList)
                {
                    var listed = ListedStruct(kind, size, element, of);
                    if (listed < 0) return $"is a list of structs in C#, but the running game has its `{part}` as {purr ?? Told(kind, size)}";
                    type = listed;
                    whole = element;
                    from = 0;
                }
                else
                {
                    if (kind != "struct" || of < 0) return $"is a struct in C#, but the running game has its `{part}` as {Told(kind, size)}";
                    type = of;
                }
                start = dot + 1;
            }
            var value = kinds & IdentityWeave.Value;
            if (value == IdentityWeave.AsCollection)
            {
                // The registration's size slot names the closed C# type. The fill's place names
                // its offset and codec together, so no schema or type lookup runs per row.
                at = host.BindCollection(IdentityWeave.Collections[bytes], shape, from);
                return at < 0 ? $"can't be read as {IdentityWeave.Collections[bytes].Name} from {purr}" : null;
            }
            if ((kinds & IdentityWeave.AsList) != 0 && value == IdentityWeave.AsFields)
            {
                // A list of structs of the game's own: its element's bytes, which each element's values are found in
                if (ListedStruct(kind, size, element, of) < 0) return $"is a list of structs in C#, but the running game has it as {purr ?? Told(kind, size)}";
                if (element > 255) return $"is a list of structs of {element} bytes each in the running game, more than plain C# reads (255). Keep what plain C# reads of it in a list of a smaller struct";
                at = from | element << 24;
                return null;
            }
            if ((kinds & IdentityWeave.AsList) != 0)
            {
                // A list is eight bytes of the game's, the packet's handle of it in the first four; what each
                // element is, the schema says by its bytes alone
                if (kind != "list" || size != 8) return $"is a list in C#, but the running game has it as {Told(kind, size)}";
                var fits = value == IdentityWeave.AsWhole || value == IdentityWeave.AsRow ? element == 1 || element == 2 || element == 4 || element == 8
                    : value == IdentityWeave.AsPlayer ? element == 4
                    : value == IdentityWeave.AsLetter ? element == 4
                    : value == IdentityWeave.AsReference ? element == 16
                    : element == bytes && element > 0 && element < 128;
                if (!fits) return $"is a list of {(value == IdentityWeave.AsWhole ? "an enum" : value == IdentityWeave.AsRow ? "assets" : value == IdentityWeave.AsPlayer ? "players" : value == IdentityWeave.AsLetter ? "characters" : value == IdentityWeave.AsReference ? "references" : bytes + " bytes each")} in C#, but the running game has it as {purr ?? "a list"} of {element} bytes each";
                at = from | element << 24;
                return null;
            }
            switch (value)
            {
            case IdentityWeave.AsText:
                // A text is eight bytes of the game's (a purr_text), the packet's handle of it in the first four (PurrText)
                if (kind != "text" || size != 8) return $"is text in C#, but the running game has it as {Told(kind, size)}";
                at = from;
                return null;
            case IdentityWeave.AsWhole:
                if ((kind != "enum" && kind != "int") || (size != 1 && size != 2 && size != 4 && size != 8)) return $"is an enum in C#, but the running game has it as {Told(kind, size)}";
                at = from | size << 24;
                return null;
            case IdentityWeave.AsRow:
                // A data type's value is its row's number, as wide as the type's rows need (an enum's, in the schema)
                if (kind != "enum" || (size != 1 && size != 2 && size != 4)) return $"is a ScriptableObject asset in C#, but the running game has it as {Told(kind, size)}";
                at = from | size << 24;
                return null;
            case IdentityWeave.AsPlayer:
                // A player is its place in the match, four bytes, which plain C# reads as a whole number
                if (purr != "PlayerID" || size != 4) return $"is a PlayerID in C#, but the running game has it as {Told(kind, size)}";
                at = from | size << 24;
                return null;
            case IdentityWeave.AsLetter:
                if (purr != "char" || size != 4) return $"is a char in C#, but the running game has it as {Told(kind, size)}";
                at = from | size << 24;
                return null;
            case IdentityWeave.AsReference:
                if (kind != "entity" || size != 16) return $"is a reference to another entity in C#, but the running game has it as {Told(kind, size)}";
                at = from;
                return null;
            default:
                // A value stored by its bytes whole is a number or a struct of Unity's, Unity.Mathematics' or the API's
                // that holds numbers alone (a vector, an Entity, Builtins.Random), laid out as the game's own of its
                // size: the API's are written from the game's (purrc --csharp-api); a struct of the game's own is
                // stored by its fields instead
                if (kind == "text" || kind == "list" || kind == "map" || kind == "grid" || size != bytes) return $"is {bytes} bytes in C#, but the running game has it as {Told(kind, size)}";
                at = from;
                return null;
            }
        }

        static string Told(string kind, int size) => $"{kind} of {size} bytes";

        // The game's struct type a list's elements are (`of`): -1 where the list's elements aren't a struct
        static int ListedStruct(string kind, int size, int element, int of) => kind == "list" && size == 8 && element > 0 ? of : -1;

#if UNITY_EDITOR
        // Where the running game has every value plain C# can be shown, read by plain code or not: what the Inspector
        // shows of an object (PurrIdentities.Inspect). Apart from `At`, so an inspected object changes nothing of what
        // a frame stores. A field the game has otherwise than C# is -1 whole, with every value of a struct.
        int[] every;
        IdentityHost everyHost;
        int everyGeneration = -1;

        protected int[] Every(IdentityHost host)
        {
            if (every != null && everyHost == host && everyGeneration == host.Generation) return every;
            everyHost = host;
            everyGeneration = host.Generation;
            every = new int[Fields.Length];
            for (var i = 0; i < every.Length; i++) Place(host, Fields[i], Sizes[i], Kinds[i], out every[i]);
            for (var i = 0; i < every.Length; i++)
            {
                if (every[i] != -1) continue; // A list's place may be below zero: its element's bytes are its top byte
                for (var k = 0; k < every.Length; k++)
                {
                    if (Top(Fields[k]) == Top(Fields[i])) every[k] = -1;
                }
            }
            return every;
        }

        // Whether the fill stores the class's own field `field`
        internal bool Shows(string field)
        {
            foreach (var value in Fields)
            {
                if (Top(value) == field) return true;
            }
            return false;
        }

        // Every value of `one` stored from its row and its local fields' (zero for none). Nothing of a class's statics
        internal virtual void Inspect(IdentityHost host, SimulatedIdentity one, IntPtr row, IntPtr local) { }
#endif
    }

    internal sealed class IdentityClass<C> : IdentityClass where C : SimulatedIdentity
    {
        C[] shown = new C[8];
        internal IdentityFill<C> Exact, Any;
        internal IdentityPut<C> Sends;

        internal IdentityClass() => Shown = shown;

        internal override void Room(int count)
        {
            if (shown.Length >= count) return;
            var room = System.Math.Max(count, shown.Length * 2);
            Array.Resize(ref shown, room);
            Shown = shown;
            Array.Resize(ref Rows, room);
            Array.Resize(ref LocalRows, room);
        }

        internal override void Fill()
        {
            if (Filling == 1) Exact(shown, Rows, LocalRows, Count, At);
            else if (Filling == 2) Any(shown, Rows, LocalRows, Count, At);
        }

        // The fill takes each instance by itself, so those to store are put side by side for it: arrays of the
        // class's own, kept and grown as the lists are
        C[] some = Array.Empty<C>();
        IntPtr[] someRows = Array.Empty<IntPtr>(), someLocal = Array.Empty<IntPtr>();

        internal override void Fill(int[] slots, int count)
        {
            if (Filling == 0) return;
            if (some.Length < count)
            {
                var room = System.Math.Max(System.Math.Max(count, 16), some.Length * 2);
                some = new C[room];
                someRows = new IntPtr[room];
                someLocal = new IntPtr[room]; // Zeros: no local field is stored this way
            }
            for (var i = 0; i < count; i++)
            {
                some[i] = shown[slots[i]];
                someRows[i] = Rows[slots[i]];
            }
            if (Filling == 1) Exact(some, someRows, someLocal, count, At);
            else Any(some, someRows, someLocal, count, At);
            Array.Clear(some, 0, count);
        }

#if UNITY_EDITOR
        readonly C[] looked = new C[1];
        readonly IntPtr[] lookedRow = new IntPtr[1], lookedLocal = new IntPtr[1];

        internal override void Inspect(IdentityHost host, SimulatedIdentity one, IntPtr row, IntPtr local)
        {
            if (Any == null) return;
            looked[0] = (C)one;
            lookedRow[0] = row;
            lookedLocal[0] = local;
            Any(looked, lookedRow, lookedLocal, 1, Every(host));
            looked[0] = null;
        }
#endif

        internal override void Put(SimulatedIdentity one, IntPtr bytes, ulong wrote)
        {
            if (Sends != null && SentAt != null) Sends((C)one, bytes, SentAt, wrote);
        }
    }

    /// <summary>Copies a frame's values into a simulated class's fields. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityFill<C>(C[] shown, IntPtr[] rows, IntPtr[] local, int count, int[] at) where C : SimulatedIdentity;

    /// <summary>Sends the <c>[Local]</c> fields plain C# wrote to the simulation. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public delegate void IdentityPut<C>(C one, IntPtr bytes, int[] at, ulong wrote) where C : SimulatedIdentity;

    /// <summary>
    /// Marks the generated field that saves a reference typed by an interface, so the Inspector can show it. Generated
    /// code only.
    /// </summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class IdentityThroughAttribute : UnityEngine.PropertyAttribute
    {
        /// <summary>The interface the field uses as its type.</summary>
        public readonly Type Interface;

        public IdentityThroughAttribute(Type face)
        {
            Interface = face;
        }
    }

    /// <summary>A <c>[Command]</c> method's command. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class IdentityCommand
    {
        /// <summary>Where the current call writes its values.</summary>
        public IntPtr Bytes;
        /// <summary>The offset of each value.</summary>
        public readonly int[] At;

        internal readonly string Name;   // The command's name in the schema
        internal readonly string Method; // ...and as C# says it (Launcher.Fire), for what is said of it
        internal readonly string[] Fields;
        internal readonly int[] Sizes, Kinds;
        internal IdentityHost Host;
        internal int Generation;
        internal int Type = -1, Size;
        // What kept a call from being sent, each said once: with no game running, and of a running game on an object
        // that shows no entity, and that the game didn't take it
        internal bool SaidNoGame, SaidNoEntity;
        internal string SaidRefused; // Why the game didn't take it, as last said

        public IdentityCommand(string name, string method, string[] fields, int[] sizes, int[] kinds)
        {
            Name = name;
            Method = method;
            Fields = fields;
            Sizes = sizes;
            Kinds = kinds;
            At = new int[fields.Length];
        }
    }

    /// <summary>A <c>[Worker]</c> method's worker in the game. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class IdentityWorker
    {
        internal readonly string Name;     // The worker's name in the schema
        internal readonly string Method;   // ...and as C# says it (Chunk.BuildMesh), for what is said of it
        internal readonly string[] Inputs; // What it takes, by name
        internal readonly int Priority;    // What its [Worker(...)] says: WorkerPriority's number
        internal IdentityHost Host;
        internal int Generation;
        internal int Index = -1;           // Its place among the running game's workers: -1 for none
        internal object Kept;              // What the host keeps of it: where each value goes, and how its result is read

        public IdentityWorker(string name, string method, int priority, string[] inputs)
        {
            Name = name;
            Method = method;
            Priority = priority;
            Inputs = inputs;
        }
    }

    public static partial class IdentityWeave
    {
        internal static Func<IdentityHost> WorkerHost;

        static InvalidOperationException MissingWorker(IdentityWorker worker) =>
            new InvalidOperationException($"Can't start compiled [Worker] {worker.Method}. Rebuild the game in Project Settings > PurrNet Cheetah.");

        public static void Works(IdentityWorker worker)
        {
            var host = IdentityHost.Current ?? WorkerHost?.Invoke();
            if (host == null || !host.WorkBegin(worker)) throw MissingWorker(worker);
        }

        public static void Give<P>(IdentityWorker worker, int input, P value) => worker.Host.WorkGive(worker, input, value);

        public static PurrTask<T> Started<T>(IdentityWorker worker)
        {
            if (!worker.Host.WorkStart<T>(worker, out var task)) throw MissingWorker(worker);
            return task;
        }

        /// <summary>
        /// Whether a <c>[View]</c> that waits is still waiting, for the entity its object shows now: it isn't run
        /// again until then. One that waited for another entity is dropped.
        /// </summary>
        public static bool Waits(PurrTask task, SimulatedIdentity one)
        {
            var state = task.state;
            if (state == null || state.done || state.gone) return false;
            if (state.began.Equals(one.shown)) return true;
            state.Abandon();
            return false;
        }

        /// <summary>Whether a static <c>[View]</c> that waits is still waiting.</summary>
        public static bool Waits(PurrTask task) => task.state != null && !task.state.done && !task.state.gone;

        /// <summary>A <c>[View]</c> that waits was run for the entity <paramref name="one"/> shows.</summary>
        public static PurrTask Began(PurrTask task, SimulatedIdentity one)
        {
            if (task.state != null) task.state.began = one.shown;
            return task;
        }

        /// <summary>
        /// A static <c>[View]</c> that waits for each entity is about to be run for those there are: the tasks of the
        /// entities its last run didn't meet (gone, or no longer what it takes) are dropped.
        /// </summary>
        public static void Waiting(ref IdentityWaits kept)
        {
            if (kept == null) kept = new IdentityWaits();
            kept.Run++;
            if (kept.Tasks.Count == 0) return;
            foreach (var pair in kept.Tasks)
                if (pair.Value.Met != kept.Run - 1 || pair.Value.State.done || pair.Value.State.gone) kept.Left.Add(pair.Key);
            foreach (var entity in kept.Left)
            {
                kept.Tasks[entity].State.Abandon();
                kept.Tasks.Remove(entity);
            }
            kept.Left.Clear();
        }

        /// <summary>Whether that view still waits for <paramref name="entity"/>: it isn't run again for it until then.</summary>
        public static bool Waits(IdentityWaits kept, Entity entity)
        {
            if (!kept.Tasks.TryGetValue(entity, out var waited)) return false;
            if (waited.State.done || waited.State.gone)
            {
                kept.Tasks.Remove(entity);
                return false;
            }
            waited.Met = kept.Run;
            return true;
        }

        /// <summary>That view was run for <paramref name="entity"/>, and waits.</summary>
        public static void Began(IdentityWaits kept, Entity entity, PurrTask task)
        {
            if (task.state == null || !task.state.Waits) return;
            task.state.began = entity;
            task.state.each = true; // Its result may be back in the frame its entity left in, before Waiting drops it
            kept.Tasks[entity] = new IdentityWaits.Waited { State = task.state, Met = kept.Run };
        }
    }

    /// <summary>The tasks of a static <c>[View]</c> that waits for each entity. Generated code only.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public sealed class IdentityWaits
    {
        internal sealed class Waited
        {
            internal TaskState State;
            internal int Met; // The run of the view that last met its entity
        }

        internal readonly Dictionary<Entity, Waited> Tasks = new Dictionary<Entity, Waited>();
        internal readonly List<Entity> Left = new List<Entity>();
        internal int Run;
    }

    /// <summary>The functions that generated code calls for simulated classes. Not for game code.</summary>
    [EditorBrowsable(EditorBrowsableState.Never)]
    public static partial class IdentityWeave
    {
        // How a field's value is laid out in the packet, against C#'s
        public const int AsBytes = 0;     // The same bytes: a number, a bool, a vector, an Entity
        public const int AsWhole = 1;     // A whole number of the schema's own width: an enum
        public const int AsText = 2;      // The packet's handle of a text: a string
        public const int AsNone = 3;      // What plain C# isn't shown and a call can't pass
        public const int AsReference = 4; // An entity: the simulated class, or the body or wheel, of that type on the GameObject showing it
        public const int AsRow = 5;       // A row of a data type, of the schema's own width: the ScriptableObject asset the build baked it from
        public const int AsPlayer = 6;    // A player's place in the match: the PlayerID PurrNet has for it
        public const int AsFields = 7;    // A struct of the game's own, a list's element: its values follow, each `list[].field`
        internal const int AsCollection = 8; // Read whole, by what holds it: a collection, an array, an object of a class of the game's
        public const int AsLetter = 9;    // A character, a whole code point of the match's: C#'s of two bytes
        internal static bool HoldsEntries(int kind) => (kind & AsList) != 0 || (kind & Value) == AsText || (kind & Value) == AsCollection;
        internal static readonly List<Type> Collections = new List<Type>();

        /// <summary>Registers the type of a woven field that is read whole, when its assembly loads.</summary>
        public static int CollectionType<T>()
        {
            var index = Collections.IndexOf(typeof(T));
            if (index >= 0) return index;
            Collections.Add(typeof(T));
            return Collections.Count - 1;
        }

        /// <summary>
        /// Reads a field whole from this frame's packet. The objects <paramref name="kept"/> has from the last frame are
        /// filled again. One the game's own code put in the field is never written: another field may have it too.
        /// </summary>
        public static T Kept<T>(IntPtr row, int slot, T had, ref T kept)
        {
            var host = IdentityHost.Current;
            return host == null ? had : kept = host.ReadKept(row, slot, had, kept);
        }
        public const int Value = 15;      // ...those, in a kind
        public const int AsList = 16;     // With one of them: a List<T> of such values
        public const int InLocal = 32;    // The field is [Local]: among the component's local fields

        internal static readonly Dictionary<Type, IdentityClass> Classes = new Dictionary<Type, IdentityClass>();
        internal static readonly List<IdentityClass> All = new List<IdentityClass>();
        internal static readonly HashSet<(Type, string)> ReadElsewhere = new HashSet<(Type, string)>();
        internal static readonly HashSet<Type> Asked = new HashSet<Type>();
        internal static readonly HashSet<Type> WrittenTypes = new HashSet<Type>();
        internal static int Version; // Moves as something more is said, for the runtime to find the classes again

        // The objects whose [Local] fields plain C# wrote since the runtime last sent them (PurrIdentities.Send)
        internal static readonly List<SimulatedIdentity> Pending = new List<SimulatedIdentity>();

        /// <summary>Registers a simulated class and the fields plain C# can read.</summary>
        public static void Class<C>(string component, string[] fields, int[] sizes, int[] kinds, int read, IdentityFill<C> exact, IdentityFill<C> any, bool plain) where C : SimulatedIdentity
        {
            if (Classes.ContainsKey(typeof(C))) return; // Said again, where Play starts with the last one's statics kept
            var said = new IdentityClass<C>
            {
                Type = typeof(C), Component = component, Fields = fields, Sizes = sizes, Kinds = kinds, Read = read, Plain = plain, Exact = exact, Any = any,
            };
            said.Index = All.Count;
            Classes[typeof(C)] = said;
            All.Add(said);
            Version++;
        }

        /// <summary>Registers the <c>[Local]</c> fields plain C# can write.</summary>
        public static void Locals<C>(string[] fields, int[] sizes, int[] kinds, IdentityPut<C> put) where C : SimulatedIdentity
        {
            if (!Classes.TryGetValue(typeof(C), out var found)) return;
            // A null layout supplies only the release callback. Keep it independent of the send path.
            if (fields == null)
            {
                found.ClearLocals ??= one => put((C)one, IntPtr.Zero, null, 0);
                return;
            }
            if (found.Sent != null) return;
            var said = (IdentityClass<C>)found;
            said.Sent = fields;
            said.SentSizes = sizes;
            said.SentKinds = kinds;
            said.Sends = put;
            Version++;
        }

        /// <summary>Records that plain C# reads a field of a simulated class from another assembly.</summary>
        public static void Reads(Type identity, string field)
        {
            if (ReadElsewhere.Add((identity, field))) Version++;
        }

        /// <summary>Records that plain C# calls <c>GetComponent</c> for a simulated class.</summary>
        public static void Asks(Type identity)
        {
            if (Asked.Add(identity)) Version++;
        }

        /// <summary>Records that plain C# writes a <c>[Local]</c> field of a simulated class.</summary>
        public static void Writes(Type identity)
        {
            if (WrittenTypes.Add(identity)) Version++;
        }

        /// <summary>Reads an integer of the width stored in <paramref name="at"/>.</summary>
        public static long Integer(IntPtr row, int at)
        {
            var offset = at & 0xFFFFFF;
            switch (at >> 24)
            {
            case 1: return Marshal.ReadByte(row, offset);
            case 2: return (ushort)Marshal.ReadInt16(row, offset);
            case 4: return Marshal.ReadInt32(row, offset);
            default: return Marshal.ReadInt64(row, offset);
            }
        }

        /// <summary>Reads a text field. Returns <paramref name="had"/> if the text didn't change.</summary>
        public static string Text(IntPtr row, int at, string had)
        {
            var host = IdentityHost.Current;
            return host == null ? had : host.Text(Marshal.ReadInt32(row, at), had);
        }

        /// <summary>
        /// Finds the object of class <typeparamref name="T"/> that a reference points to, or null if no object shows
        /// it.
        /// </summary>
        public static T Refer<T>(IntPtr row, int at, T had) where T : SimulatedIdentity
        {
            var birth = (ulong)Marshal.ReadInt64(row, at);
            var lineage = (ulong)Marshal.ReadInt64(row, at + 8);
            if ((birth | lineage) == 0) return null;
            if (!ReferenceEquals(had, null) && had.shown.birth == birth && had.shown.lineage == lineage) return had.lost ? null : had;
            var beside = IdentityHost.Current?.Beside(new Entity(birth, lineage));
            return beside == null ? null : Beside<T>(beside);
        }

        /// <summary>
        /// Finds the object that implements interface <typeparamref name="T"/> that a reference points to, or null if
        /// no object shows it.
        /// </summary>
        public static T ReferThrough<T>(IntPtr row, int at, T had) where T : class
        {
            var birth = (ulong)Marshal.ReadInt64(row, at);
            var lineage = (ulong)Marshal.ReadInt64(row, at + 8);
            if ((birth | lineage) == 0) return null;
            if (had is SimulatedIdentity was && was.shown.birth == birth && was.shown.lineage == lineage) return was.lost ? null : had;
            var beside = IdentityHost.Current?.Beside(new Entity(birth, lineage));
            return beside == null ? null : Implementer<T>(beside);
        }

        /// <summary>
        /// Finds the physics body, wheel, animator or character controller that a reference points to, or null if no object shows it.
        /// </summary>
        public static T ReferBody<T>(IntPtr row, int at, T had) where T : global::UnityEngine.Component
        {
            var birth = (ulong)Marshal.ReadInt64(row, at);
            var lineage = (ulong)Marshal.ReadInt64(row, at + 8);
            if ((birth | lineage) == 0) return null;
            var host = IdentityHost.Current;
            return host == null ? had : host.BodyOn<T>(new Entity(birth, lineage));
        }

#if PURR_UNITY_AI
#pragma warning disable 618 // Unity's older OffMeshLink, which scenes still have
        /// <summary>
        /// Whether an agent is on a NavMesh Link: one of the match's, where the link is. It's what <c>link.occupied</c> reads in
        /// plain C#, as Unity's own says it of Unity's agents alone.
        /// </summary>
        public static bool Occupied(global::UnityEngine.Component link)
        {
            var host = IdentityHost.Current;
            if (host != null && host.LinkOccupied(link, out var occupied)) return occupied;
#if PURR_AI_NAVIGATION_2
            if (link is global::Unity.AI.Navigation.NavMeshLink its) return its.occupied;
#endif
            return ((global::UnityEngine.AI.OffMeshLink)link).occupied;
        }
#pragma warning restore 618
#endif

        /// <summary>Finds the ScriptableObject asset a field refers to, or null for none.</summary>
        public static T Row<T>(IntPtr row, int at) where T : global::UnityEngine.ScriptableObject
        {
            var host = IdentityHost.Current;
            if (host == null) return null;
            var assets = IdentityRows<T>.Of(host);
            var number = (ulong)Integer(row, at);
            return number < (ulong)assets.Length ? assets[number] : null;
        }

        /// <summary>Reads a player field, or <c>default</c> for none.</summary>
        public static PlayerID Player(IntPtr row, int at)
        {
            var host = IdentityHost.Current;
            return host == null ? default : host.Player((uint)Integer(row, at));
        }

        /// <summary>Reads a character. '\uFFFD' for one past what a C# char holds, such as an emoji.</summary>
        public static char Character(IntPtr row, int at)
        {
            var code = (uint)Integer(row, at);
            return code <= 0xFFFFu ? (char)code : '\uFFFD';
        }

        /// <summary>
        /// The player's number in the match, or 0 for the server and for a player who isn't in the match.
        /// </summary>
        public static long PlaceOf(PlayerID player)
        {
            var host = IdentityHost.Current;
            return host == null ? 0 : host.Place(player);
        }

        /// <summary>
        /// The number the build gave an asset, or 0 for null. Logs an error once if the asset isn't in the build.
        /// </summary>
        public static long RowOf<T>(T asset) where T : global::UnityEngine.ScriptableObject
        {
            if (asset == null) return 0;
            var host = IdentityHost.Current;
            if (host == null) return 0;
            if (IdentityRows<T>.Number(host, asset, out var number)) return number;
            if (!IdentityRows<T>.SaidUnknown)
                host.Say($"Purr: {asset.name} isn't a {typeof(T).Name} asset the game was built with, so the simulation got null. Use a {typeof(T).Name} asset from the project's Assets folder.", asset);
            IdentityRows<T>.SaidUnknown = true;
            return 0;
        }

        /// <summary>The elements of a list field this frame, with their count and size.</summary>
        public static IntPtr Elements(IntPtr row, int at, out int count, out int stride)
        {
            stride = (int)((uint)at >> 24);
            count = 0;
            var host = IdentityHost.Current;
            return host == null ? IntPtr.Zero : host.List(Marshal.ReadInt32(row, at & 0xFFFFFF), stride, out count);
        }

        /// <summary>
        /// Copies a list of plain values from the frame. False if it can't, and then the list is unchanged.
        /// </summary>
        public static bool Stored(object list, IntPtr row, int at, int size)
        {
            var host = IdentityHost.Current;
            return host != null && at >> 24 == size && host.Store(list, Marshal.ReadInt32(row, at & 0xFFFFFF), size);
        }

        /// <summary>
        /// <c>GetComponent</c> for a simulated class. Null if the entity no longer has the component.
        /// </summary>
        public static T Get<T>(global::UnityEngine.Component from) where T : SimulatedIdentity
        {
            if (from is SimulatedIdentity self && self.beside != null) return Beside<T>(self.beside);
            return Present(from.GetComponent<T>());
        }

        public static T Get<T>(global::UnityEngine.GameObject from) where T : SimulatedIdentity => Present(from.GetComponent<T>());

        /// <summary>The physics body or animator on this object, or null.</summary>
        public static T Own<T>(SimulatedIdentity one) where T : global::UnityEngine.Component
        {
            var owns = one.owns;
            if (owns != null)
                for (var i = 0; i < owns.Length; i++)
                    if (owns[i] is T kept && kept != null)
                        return kept;
            var found = one.GetComponent<T>();
            if (found == null) return null;
            var grown = new global::UnityEngine.Component[owns == null ? 1 : owns.Length + 1];
            if (owns != null) Array.Copy(owns, grown, owns.Length);
            grown[grown.Length - 1] = found;
            one.owns = grown;
            return found;
        }

        public static bool TryGet<T>(global::UnityEngine.Component from, out T found) where T : SimulatedIdentity
        {
            found = Get<T>(from);
            return !ReferenceEquals(found, null);
        }

        public static bool TryGet<T>(global::UnityEngine.GameObject from, out T found) where T : SimulatedIdentity
        {
            found = Get<T>(from);
            return !ReferenceEquals(found, null);
        }

        /// <summary>
        /// <c>GetComponent</c> for an interface of simulated classes. Null if the entity no longer has the class.
        /// </summary>
        public static T GetThrough<T>(global::UnityEngine.Component from) where T : class
        {
            if (from is SimulatedIdentity self && self.beside != null) return Implementer<T>(self.beside);
            return Implementing(from.GetComponent<T>());
        }

        public static T GetThrough<T>(global::UnityEngine.GameObject from) where T : class => Implementing(from.GetComponent<T>());

        public static bool TryGetThrough<T>(global::UnityEngine.Component from, out T found) where T : class
        {
            found = GetThrough<T>(from);
            return !ReferenceEquals(found, null);
        }

        public static bool TryGetThrough<T>(global::UnityEngine.GameObject from, out T found) where T : class
        {
            found = GetThrough<T>(from);
            return !ReferenceEquals(found, null);
        }

        /// <summary>
        /// <c>GetComponent</c> from an <c>Entity</c> in plain C#. Null if no object shows the entity or it doesn't have
        /// the component.
        /// </summary>
        public static T Get<T>(Entity from) where T : SimulatedIdentity
        {
            var host = IdentityHost.Current;
            if (host == null || from == default) return null;
            var beside = host.Beside(from);
            return beside == null ? null : Beside<T>(beside);
        }

        public static bool TryGet<T>(Entity from, out T found) where T : SimulatedIdentity
        {
            found = Get<T>(from);
            return !ReferenceEquals(found, null);
        }

        /// <summary>The value of an entity's component struct this frame, or default if it doesn't have one.</summary>
        public static T Read<T>(Entity from) where T : struct
        {
            var value = default(T);
            var host = IdentityHost.Current;
            if (host != null) IdentityValues<T>.Of(host).Read(from, ref value);
            return value;
        }

        public static bool TryRead<T>(Entity from, out T found) where T : struct
        {
            found = default;
            var host = IdentityHost.Current;
            return host != null && IdentityValues<T>.Of(host).Read(from, ref found);
        }

        /// <summary>The same for the entity a simulated object shows, which a <c>[View]</c> of its own reads.</summary>
        public static bool TryReadOn<T>(SimulatedIdentity one, out T found) where T : struct
        {
            found = default;
            var host = IdentityHost.Current;
            return host != null && IdentityValues<T>.Of(host).Read(one, ref found);
        }

        /// <summary><c>HasComponent</c> for an <c>Entity</c> in plain C#.</summary>
        public static bool Has<T>(Entity from)
        {
            var host = IdentityHost.Current;
            if (host == null || from == default) return false;
            return IdentityHost.Has<T>(host, from);
        }

        static T Beside<T>(SimulatedIdentity[] all) where T : SimulatedIdentity
        {
            for (var i = 0; i < all.Length; i++)
            {
                if (all[i] is T found) return Present(found);
            }
            return null;
        }

        // ...of an interface: the first class that implements it, as the bake lets an object have one
        static T Implementer<T>(SimulatedIdentity[] all) where T : class
        {
            for (var i = 0; i < all.Length; i++)
            {
                if (all[i] is T found) return ReferenceEquals(Present(all[i]), null) ? null : found;
            }
            return null;
        }

        // Unity's own null for one that is destroyed, and none for one its entity lost
        static T Present<T>(T found) where T : SimulatedIdentity => found != null && !found.lost ? found : null;

        // ...of what Unity's GetComponent of an interface found: a simulated class is as Present has it
        static T Implementing<T>(T found) where T : class => found is SimulatedIdentity one && ReferenceEquals(Present(one), null) ? null : found;

        /// <summary>
        /// Marks a <c>[Local]</c> field that plain C# wrote, so it is sent to the simulation before the next frame's
        /// views.
        /// </summary>
        public static void Wrote(SimulatedIdentity one, int field)
        {
            if (one.wrote == 0)
            {
                // With no game to send them to and nothing taking them (a script that runs in the editor outside
                // Play), the list is started over rather than kept growing
                if (Pending.Count >= 4096 && IdentityHost.Current == null) Forget();
                Pending.Add(one);
            }
            one.wrote |= 1ul << field;
        }

        // Nothing written is waiting to be sent: as Play starts, and as a game stops
        internal static void Forget()
        {
            for (var i = 0; i < Pending.Count; i++) Pending[i].wrote = 0;
            Pending.Clear();
        }

        /// <summary>Writes an enum into the <c>[Local]</c> fields being sent.</summary>
        public static void Whole(IntPtr bytes, int at, long number)
        {
            var offset = at & 0xFFFFFF;
            switch (at >> 24)
            {
            case 1: Marshal.WriteByte(bytes, offset, (byte)number); break;
            case 2: Marshal.WriteInt16(bytes, offset, (short)number); break;
            case 4: Marshal.WriteInt32(bytes, offset, (int)number); break;
            default: Marshal.WriteInt64(bytes, offset, number); break;
            }
        }

        /// <summary>Writes text into the <c>[Local]</c> fields being sent.</summary>
        public static void Hold(IntPtr bytes, int at, string text)
        {
            var host = IdentityHost.Current;
            if (host != null) Marshal.WriteInt32(bytes, at, host.LocalHold(text));
        }

        /// <summary>Writes an object reference into the <c>[Local]</c> fields being sent.</summary>
        public static void Name(IntPtr bytes, int at, SimulatedIdentity named)
        {
            var entity = ReferenceEquals(named, null) ? default : named.shown;
            Marshal.WriteInt64(bytes, at, (long)entity.birth);
            Marshal.WriteInt64(bytes, at + 8, (long)entity.lineage);
        }

        /// <summary>Writes which entity the object of a physics body or wheel shows, or none.</summary>
        public static void NameBody(IntPtr bytes, int at, global::UnityEngine.Component named)
        {
            var host = IdentityHost.Current;
            var entity = host == null || named == null ? default : host.EntityOf(named);
            Marshal.WriteInt64(bytes, at, (long)entity.birth);
            Marshal.WriteInt64(bytes, at + 8, (long)entity.lineage);
        }

        /// <summary>Starts sending a <c>[Command]</c>. If it can't be sent, logs why once and returns false.</summary>
        public static bool Begin(IdentityCommand command, SimulatedIdentity to)
        {
            if (!Begin(command)) return false;
            if (to.shown != default) return true;
            if (!command.SaidNoEntity) command.Host.Say($"Purr: {command.Method} was called on {to.name}, which has no entity in the match now, so nothing was sent. Wait for target.entity != default on the current object before calling the command.", to);
            command.SaidNoEntity = true;
            return false;
        }

        /// <summary>Starts sending a static <c>[Command]</c>.</summary>
        public static bool Begin(IdentityCommand command)
        {
            var host = IdentityHost.Current;
            if (host == null)
            {
                if (!command.SaidNoGame) global::UnityEngine.Debug.LogError($"Purr: {command.Method} was called with no game running, so nothing was sent. Commands only work in Play.");
                command.SaidNoGame = true;
                return false;
            }
            command.SaidNoGame = false;
            if (command.Host != host || command.Generation != host.Generation) Find(command, host);
            if (command.Type < 0) return false;
            command.Bytes = host.Begin(command.Size);
            return command.Bytes != IntPtr.Zero;
        }

        // The command in the running game: its type, and where each value the method takes is in it. One the game has
        // otherwise than C# is sent never, and said once.
        static void Find(IdentityCommand command, IdentityHost host)
        {
            command.Host = host;
            command.Generation = host.Generation;
            command.SaidNoEntity = false;
            command.SaidRefused = null;
            command.Type = -1;
            var type = host.TypeNamed(command.Name, out command.Size, out var what);
            string why = null;
            if (type < 0 || what != "command") why = $"the running game has no command `{command.Name}`";
            for (var i = 0; why == null && i < command.Fields.Length; i++)
            {
                if ((command.Kinds[i] & AsList) != 0 || command.Fields[i].IndexOf('.') >= 0)
                {
                    var mismatch = IdentityClass.Place(host, command.Name, type, command.Size, command.Fields[i], command.Sizes[i], command.Kinds[i], out command.At[i]);
                    if (mismatch != null) why = $"`{command.Fields[i]}` {mismatch}";
                    continue;
                }
                if (!host.Field(type, command.Fields[i], out var offset, out var size, out var kind, out _, out _, out var purr, out _)) why = $"the running game's `{command.Name}` has no `{command.Fields[i]}`";
                else if (offset < 0 || size <= 0 || offset + size > command.Size) why = $"`{command.Fields[i]}` doesn't fit in the running game's command";
                else if (command.Kinds[i] == AsNone) why = $"`{command.Fields[i]}` is a type plain C# can't pass yet (use plain values, text, structs with accessible fields or lists of plain values and structs without text or nested lists)";
                else if (command.Kinds[i] == AsText ? kind != "text" || size != 8
                         : command.Kinds[i] == AsWhole ? (kind != "enum" && kind != "int") || (size != 1 && size != 2 && size != 4 && size != 8)
                         : command.Kinds[i] == AsRow ? kind != "enum" || (size != 1 && size != 2 && size != 4)
                         : command.Kinds[i] == AsPlayer ? purr != "PlayerID" || size != 4
                         : command.Kinds[i] == AsLetter ? purr != "char" || size != 4
                         : kind == "text" || kind == "list" || kind == "struct" || size != command.Sizes[i])
                    why = $"`{command.Fields[i]}` is {kind} of {size} bytes in the running game, but C# passes another type";
                else command.At[i] = command.Kinds[i] == AsWhole || command.Kinds[i] == AsRow || command.Kinds[i] == AsPlayer || command.Kinds[i] == AsLetter ? offset | size << 24 : offset;
            }
            if (why == null)
            {
                command.Type = type;
                return;
            }
            host.Say($"Purr: {command.Method} can't be sent: {why}. Build the game again (see the Console if it fails).", null);
        }

        /// <summary>Writes text into the command.</summary>
        public static void Put(IdentityCommand command, int value, string text)
        {
            Marshal.WriteInt32(command.Bytes, command.At[value], command.Host.Hold(text));
        }

        /// <summary>Reserves one list in the command's payload. Called only for a non-empty list.</summary>
        public static byte[] CommandItems(IdentityCommand command, int value, int count, out int start, out int stride)
        {
            var at = command.At[value];
            stride = (int)((uint)at >> 24);
            var size = checked(count * stride);
            var bytes = command.Host.CommandItems(size, out start, out var handle);
            // Only a struct written field by field can leave padding from the previous command.
            if ((command.Kinds[value] & Value) == AsFields) Array.Clear(bytes, start, size);
            Marshal.WriteInt32(command.Bytes, at & 0xFFFFFF, handle);
            return bytes;
        }

        /// <summary>Sends the command to the entity that <paramref name="to"/> shows.</summary>
        public static void Send(IdentityCommand command, SimulatedIdentity to) => Send(command, to.shown);

        /// <summary>Sends the command to an entity, or to the whole match if none.</summary>
        public static void Send(IdentityCommand command, Entity to)
        {
            if (command.Host.Send(command.Type, to, command.Size)) return;
            var why = command.Host.Refused();
            if (why == command.SaidRefused) return;
            command.SaidRefused = why;
            command.Host.Say($"Purr: {command.Method} wasn't sent: {why}", null);
        }
    }
}
