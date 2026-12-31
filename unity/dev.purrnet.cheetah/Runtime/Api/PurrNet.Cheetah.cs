// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Purr as C#: what game code compiles against. The lowering reads these declarations and runs none of their bodies: plain
// C# that calls one is told where the line belongs (PlainCSharp.Simulated).

using System;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Marks a struct as a component: data an entity can have. The match keeps it the same on every machine.
    /// </summary>
    public interface IComponent { }

    /// <summary>Marks a struct as a singleton: data the match has one of, like the score or the round.</summary>
    public interface ISingleton { }

    /// <summary>
    /// Marks a struct as an event. Send it with <c>Send</c>, and handle it with <c>[On&lt;T&gt;]</c>.
    /// </summary>
    public interface IEvent { }

    /// <summary>
    /// Marks a struct as the players' input: what each player does, sent every tick. Set it with
    /// <c>Session.SetInput</c>. A <c>[Simulate]</c> method that takes it as a parameter reads the input of the object's
    /// owner.
    /// </summary>
    public interface IInput { }

    /// <summary>
    /// Marks a struct as a scene that <c>Scene.Load</c> can load. It becomes a component of the scene's root entity.
    /// </summary>
    public interface IScene { }

    // What a static method is to Purr.

    /// <summary>
    /// Runs this method every simulation tick, once per matching entity, or once if it needs none. <para> Methods that
    /// touch the same data run in script path order, then from top to bottom in each script. Moving or renaming a
    /// script can change that order. To fix an order, use <see cref="BeforeAttribute"/>, <see cref="AfterAttribute"/>,
    /// <see cref="BeforeAttribute{T}"/>, <see cref="AfterAttribute{T}"/> or <see cref="StageAttribute"/>. The
    /// engine's own order, like Unity's Script Execution Order or Godot's process priority, has no effect. </para>
    /// <para> <see cref="Match"/> has the tick's length. Don't name the method after one the engine calls, like Unity's
    /// <c>Update</c> or Godot's <c>_Process</c>. </para>
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse] public sealed class SimulateAttribute : Attribute { }

    // Simulate, View, On<T>, OnChanged and Command hand their method to the simulation, which calls it: JetBrains' mark (in
    // Unity's UnityEngine.CoreModule, and Godot's addon has its own) tells Rider so, so it isn't shown unused; the
    // analyzer's UnusedSuppressor tells Visual Studio's and VS Code's IDE0051 the same.
    /// <summary>
    /// Runs this method every frame on the main thread: once per object for a simulated class, or once for a static
    /// method. It can read the match, write <c>[Local]</c> fields and use the engine's objects. Add <see
    /// cref="NativeAttribute"/> to compile it with the simulation.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method), JetBrains.Annotations.MeansImplicitUse] public sealed class ViewAttribute : Attribute { }

    /// <summary>
    /// Makes a call of this method from simulated code a view: <c>PlayHit(amount);</c> means <c>View(() =>
    /// PlayHit(amount));</c>. The arguments are worked out at the call, and the method runs once on each machine after
    /// the tick, as plain C# that can use the engine's objects but can't change the match. It runs as predicted and isn't
    /// undone; add <see cref="VerifiedAttribute"/> to wait until the server confirms the tick. Called on another
    /// simulated object (<c>enemy.PlayHit(5)</c>) it runs on that object. A static one runs once on each machine.
    /// From a <c>[View]</c>, an <c>[On&lt;T&gt;, Local]</c> method or plain C#, it is an ordinary call.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)] public sealed class ViewCallAttribute : Attribute { }

    /// <summary>
    /// On a standalone static method, runs compiled code synchronously on the caller's values and
    /// borrows arrays for the duration of the call. Requires no runner.
    /// Compiles a <c>[View]</c> to native code that runs before the frame's other views. It can read the match and
    /// write <c>[Local]</c> fields, but can't use the engine's objects.
    /// </summary>
    [AttributeUsage(AttributeTargets.Method)] public sealed class NativeAttribute : Attribute { }

#if !GODOT
    /// <summary>Built-in simulation events, handled with <c>[On&lt;Events.Spawned&gt;]</c>.</summary>
    public static partial class Events
    {
        /// <summary>
        /// The object or this script was enabled, like Unity's <c>OnEnable</c>. Also sent when it spawns enabled.
        /// </summary>
        public struct Enabled : IEvent { }

        /// <summary>
        /// The object or this script was disabled, like Unity's <c>OnDisable</c>. Also sent when it is destroyed while
        /// enabled.
        /// </summary>
        public struct Disabled : IEvent { }
    }
#endif

    // Entity filters of a system, handler or view, of a query's row struct, or of one query parameter
    // (`[With<Fighter>] Query<Placed> rivals`), added to its row's own: PurrNet.Cheetah.Generic.cs. These two, the typeof
    // form, still compile, but completion offers only the generic ones.
    [System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct | AttributeTargets.Parameter, AllowMultiple = true)]
    public sealed class WithAttribute : Attribute
    {
        /// <summary>Only entities that have this component. <c>[With&lt;T&gt;]</c> does the same.</summary>
        public WithAttribute(Type component) { }

        /// <summary>Looks for a component of this machine's own: <c>[With&lt;Sun&gt;(Local = true)]</c>.</summary>
        public bool Local;
    }

    [System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
    [AttributeUsage(AttributeTargets.Method | AttributeTargets.Struct | AttributeTargets.Parameter, AllowMultiple = true)]
    public sealed class WithoutAttribute : Attribute
    {
        /// <summary>Only entities that don't have this component. <c>[Without&lt;T&gt;]</c> does the same.</summary>
        public WithoutAttribute(Type component) { }

        /// <summary>Looks for a component of this machine's own: <c>[With&lt;Sun&gt;(Local = true)]</c>.</summary>
        public bool Local;
    }

    /// <summary>
    /// Gives a struct's field a default: <c>[Default(100)] public int health;</c> is 100 wherever a value is made
    /// without setting it. It can be a number, a bool, text, an enum's member, a vector (<c>[Default(0f, 1f, 0f)]</c>)
    /// or a list's elements (<c>[Default(new[] { 0, 1, 2 })]</c>).
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)]
    public sealed class DefaultAttribute : Attribute
    {
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(float value) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(int value) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(bool value) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(params float[] components) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(string value) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(object member) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(int[] items) { }
        /// <inheritdoc cref="DefaultAttribute"/>
        public DefaultAttribute(string[] items) { }
    }

    /// <summary>
    /// A place: a number or a vector. Views move it smoothly between ticks, and ease it to its right place after a
    /// wrong prediction. Simulated code reads the exact value.
    /// </summary>
    [AttributeUsage(AttributeTargets.Field)] public sealed class PositionAttribute : Attribute { }

    /// <summary>
    /// Only on this machine. <para> On a field, component, singleton or event: it is never sent or rolled back, and
    /// views and other local code use it. </para> <para> On an <c>[On&lt;T&gt;]</c> or <c>[OnChanged]</c> method: it
    /// runs on this machine as plain C#, for sounds, effects and UI. It can use the engine's objects, but can't change
    /// the match. </para>
    /// </summary>
    [AttributeUsage(AttributeTargets.Struct | AttributeTargets.Field | AttributeTargets.Method | AttributeTargets.Parameter)] public sealed class LocalAttribute : Attribute { }

    // An entity: laid out as the game's C# and Unity's package have it (two words, the runtime's PurrEntityId), so an
    // entity field of a component reads as it is in Unity. Both zero is none.
    // [Serializable] with nothing Unity saves (it never saves a readonly field): an entity is one of a match that is
    // running, so there is nothing to author or keep in a scene, and what the Inspector sets is a GameObject, a
    // Transform or a script field, which the bake makes the entity. The attribute is what stops Unity 7000's UAC1001
    // ("type 'Entity' is skipped by serialization") at every such field; a field of it adds no line to a prefab's or
    // a scene's file.
    /// <summary>
    /// An entity of the match, the same on every machine. Keep one in a field to remember a target. The default is no
    /// entity.
    /// </summary>
    [Serializable]
    public struct Entity : IEquatable<Entity>
    {
        /// <summary>Half of what tells it from every other one. Compare the whole with <c>==</c>.</summary>
        public readonly ulong birth;

        /// <summary>The other half of what tells it from every other one. Compare the whole with <c>==</c>.</summary>
        public readonly ulong lineage;

        /// <summary>An entity from its two halves, like one you saved.</summary>
        public Entity(ulong birth, ulong lineage)
        {
            this.birth = birth;
            this.lineage = lineage;
        }

        /// <summary>Destroys the entity at the end of the tick. Simulated code only.</summary>
        public void Destroy() => throw PlainCSharp.Simulated("Entity.Destroy");

        /// <summary>Sends an event to this entity, handled at the end of the tick. Simulated code only.</summary>
        public void Send<T>(T value) where T : struct, IEvent => throw PlainCSharp.Simulated("Entity.Send");

        public static bool operator ==(Entity a, Entity b) => a.birth == b.birth && a.lineage == b.lineage;
        public static bool operator !=(Entity a, Entity b) => !(a == b);

        /// <summary>Whether both are the same entity.</summary>
        public bool Equals(Entity other) => this == other;
        public override bool Equals(object other) => other is Entity e && this == e;
        public override int GetHashCode() => unchecked(birth.GetHashCode() * 397 ^ lineage.GetHashCode());
    }

    // An entity of this machine's local world, laid out as Entity is: the local world's handles are a namespace of their
    // own, so one is never an Entity. A script finds the GameObject showing one (a view rule's) by
    // PurrRunner.GameObjectOf. Both zero is none. [Serializable] as Entity is, and for the same reason.
    /// <summary>
    /// An entity that exists only on this machine, made with <c>Local.Spawn</c>. The default is no entity.
    /// </summary>
    [Serializable]
    public partial struct LocalEntity : IEquatable<LocalEntity>
    {
        /// <summary>Half of what tells it from every other one. Compare the whole with <c>==</c>.</summary>
        public readonly ulong birth;

        /// <summary>The other half of what tells it from every other one. Compare the whole with <c>==</c>.</summary>
        public readonly ulong lineage;

        /// <summary>An entity from its two halves.</summary>
        public LocalEntity(ulong birth, ulong lineage)
        {
            this.birth = birth;
            this.lineage = lineage;
        }

        public static bool operator ==(LocalEntity a, LocalEntity b) => a.birth == b.birth && a.lineage == b.lineage;
        public static bool operator !=(LocalEntity a, LocalEntity b) => !(a == b);

        /// <summary>Whether both are the same entity.</summary>
        public bool Equals(LocalEntity other) => this == other;
        public override bool Equals(object other) => other is LocalEntity e && this == e;
        public override int GetHashCode() => unchecked(birth.GetHashCode() * 397 ^ lineage.GetHashCode());
    }

    // A player of a match is a PlayerID (`using PurrNet;`). Plain C# sees the match place on Cheetah's own
    // network and the corresponding PurrNet player on a NetworkManager

    // What match code does to the world: `using static PurrNet.Cheetah.Match;`. A component is a struct that implements
    // IComponent, or a simulated identity (a class, whose `new` here is the component's value).
    /// <summary>
    /// The match: spawn entities, send events, find objects and read its clock. With <c>using static
    /// PurrNet.Cheetah.Match;</c> you can leave out <c>Match.</c>.
    /// </summary>
    public static partial class Match
    {
        /// <summary>
        /// Spawns an entity with these components at the end of the tick: <c>Spawn(new Body { radius = 2 }, new
        /// Ball())</c>. Simulated code only.
        /// </summary>
        public static Entity Spawn<T1>(T1 a) where T1 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2>(T1 a, T2 b) where T1 : IComponent where T2 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3, T4, T5>(T1 a, T2 b, T3 c, T4 d, T5 e)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3, T4, T5, T6>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3, T4, T5, T6, T7>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        public static Entity Spawn<T1, T2, T3, T4, T5, T6, T7, T8>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g, T8 h)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent where T8 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");

        /// <summary>
        /// Spawns an entity with these components at the end of the tick, and sends it only to players who can see
        /// <paramref name="inChunk"/>. Simulated code only.
        /// </summary>
        public static Entity Spawn<T1>(T1 a, Chunk inChunk) where T1 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        public static Entity Spawn<T1, T2>(T1 a, T2 b, Chunk inChunk) where T1 : IComponent where T2 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        public static Entity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c, Chunk inChunk)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        public static Entity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d, Chunk inChunk)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => throw PlainCSharp.Simulated("Match.Spawn");

        /// <summary>
        /// Sends an event to the whole match, handled at the end of the tick. To send it to one entity, use
        /// <c>entity.Send(value)</c>. Simulated code only.
        /// </summary>
        public static void Send<T>(T value) where T : struct, IEvent => throw PlainCSharp.Simulated("Match.Send");

        /// <summary>
        /// Mark this simulation tick as the last one. The rest of the tick runs, and a prediction can still
        /// roll back. Keep the outcome in game state.
        /// </summary>
        public static void Finish() => throw new System.InvalidOperationException(
            "Match.Finish() needs simulated code. Call it from a [Simulate] method. To leave this machine's session, use Session.Leave().");

        /// <summary>
        /// The <typeparamref name="T"/> that <paramref name="id"/> owns, in simulated code and in plain C#. If they own
        /// several, the oldest. <c>false</c> and <c>null</c> if they own none.
        /// </summary>
#if GODOT
        public static bool TryGetPlayer<T>(PlayerID id, out T player) where T : class, ISimulatedNode => PurrGodotBridge.TryGetPlayer(id, out player);
#else
        public static bool TryGetPlayer<T>(PlayerID id, out T player) where T : SimulatedIdentity => IdentityHost.TryGetPlayer(id, out player);
#endif

        /// <summary>
        /// The <typeparamref name="T"/> that this machine's player owns, in <c>[View]</c> methods and plain C#. Can't be
        /// used in simulated code, because it differs between machines: take <c>[Sender]</c> in a <c>[Command]</c>.
        /// </summary>
#if GODOT
        public static bool TryGetLocalPlayer<T>(out T player) where T : class, ISimulatedNode => PurrGodotBridge.TryGetLocalPlayer(out player);
#else
        public static bool TryGetLocalPlayer<T>(out T player) where T : SimulatedIdentity => IdentityHost.TryGetLocalPlayer(out player);
#endif

        /// <summary>
        /// Each player's <typeparamref name="T"/>, the oldest first, in simulated code and in plain C#. One for each
        /// player, and none for objects nobody owns.
        /// </summary>
#if GODOT
        public static T[] AllPlayers<T>() where T : class, ISimulatedNode => PurrGodotBridge.AllPlayers<T>();
#else
        public static T[] AllPlayers<T>() where T : SimulatedIdentity => IdentityHost.AllPlayers<T>();
#endif

        // Every entity that has the identity, in a foreach: a query over it, each row a typed handle. In plain C#, the
        // rows of a component struct this frame shows (Found).
#if GODOT
        /// <summary>
        /// Every entity with <typeparamref name="T"/>, for a <c>foreach</c>: <c>foreach (var enemy in
        /// FindAll&lt;Enemy&gt;())</c>. In plain C# it finds what this frame shows, read-only.
        /// </summary>
        public static Found<T> FindAll<T>() => PurrGodotBridge.FindAll<T>();

        // (The clock, which plain C# reads in Godot, in Godot's casing: PurrNet.Cheetah.Godot.cs)
#else
        /// <summary>
        /// Every entity with <typeparamref name="T"/>, for a <c>foreach</c>: <c>foreach (var enemy in
        /// FindAll&lt;Enemy&gt;())</c>. In plain C# it finds this frame's component structs, read-only.
        /// </summary>
        public static Found<T> FindAll<T>() => FoundRows.Of<T>();

        /// <summary>
        /// The tick's length in seconds, scaled by <c>Match.timeScale</c>. In <c>FixedUpdate</c>, the fixed step's
        /// length.
        /// </summary>
        public static float deltaTime => throw PlainCSharp.Simulated("Match.deltaTime");

        /// <summary>The length of a tick in seconds, not scaled by <c>Match.timeScale</c>.</summary>
        public static float fixedDeltaTime => throw PlainCSharp.Simulated("Match.fixedDeltaTime");

        /// <summary>Seconds since the match started, scaled by <c>Match.timeScale</c>.</summary>
        public static float time => throw PlainCSharp.Simulated("Match.time");

        /// <summary>
        /// Seconds since the match last loaded a scene alone (<c>SceneManager.LoadScene</c>), scaled by
        /// <c>Match.timeScale</c>: Unity's <c>Time.timeSinceLevelLoad</c>, in the match's time.
        /// </summary>
        public static float timeSinceLevelLoad => throw PlainCSharp.Simulated("Match.timeSinceLevelLoad");

        /// <summary>The match's time at the last fixed step, in seconds.</summary>
        public static float fixedTime => throw PlainCSharp.Simulated("Match.fixedTime");

        /// <summary>The tick's length in seconds, not scaled.</summary>
        public static float unscaledDeltaTime => throw PlainCSharp.Simulated("Match.unscaledDeltaTime");

        /// <summary>Seconds since the match started, not scaled.</summary>
        public static float unscaledTime => throw PlainCSharp.Simulated("Match.unscaledTime");

        /// <summary>The match's speed: 0 pauses it, 1 is normal speed.</summary>
        public static float timeScale { get => throw PlainCSharp.Simulated("Match.timeScale"); set => throw PlainCSharp.Simulated("Match.timeScale"); }

        /// <summary>The current tick, counting from 0.</summary>
        public static int tick => throw PlainCSharp.Simulated("Match.tick");

        /// <summary>The length of a tick in seconds.</summary>
        public static float dt => throw PlainCSharp.Simulated("Match.dt");

        /// <summary>Seconds since the match started.</summary>
        public static float t => throw PlainCSharp.Simulated("Match.t");
#endif
    }
}
