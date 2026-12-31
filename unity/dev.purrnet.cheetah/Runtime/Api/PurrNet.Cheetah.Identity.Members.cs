// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// The members of a simulated class: what a script that derives from SimulatedIdentity calls on itself. Written once, for
// both engines. Unity has one base and compiles this file. Godot has a base for each kind of node, and C# has no way to
// give several classes the same members, so build.mjs writes these into each of them (Simulated.Members.g.cs in the
// addon): one changed here is changed in all.
//
// The lowering reads these declarations and runs none of their bodies. Plain C# that calls one gets what the frame shows
// where the member reads (HasComponent), and is told where the line belongs where it would change the match
// (PlainCSharp.Simulated).

using System;
#if GODOT
using Godot;
#else
using UnityEngine;
#endif

namespace PurrNet.Cheetah
{
    public abstract partial class SimulatedIdentity
    {
#if GODOT
        /// <summary>The entity this node shows, or none if it shows none.</summary>
        public Entity Entity { get; private set; }

        /// <summary>Whether this node shows an entity of the match.</summary>
        public bool Alive { get; private set; }

        /// <summary>The player who owns this entity, or <c>default</c> if nobody does.</summary>
        public PlayerID OwnerId { get; private set; }

        /// <summary>
        /// Whether this machine's player owns this entity. Can't be used in simulated code, because it differs between
        /// machines.
        /// </summary>
        public bool IsOwner { get; private set; }
#else
        /// <summary>The entity this object shows, or none if it shows none.</summary>
        public Entity entity => shown;

        /// <summary>The player who owns this entity, or <c>default</c> if nobody does.</summary>
        public PlayerID owner => IdentityHost.OwnerOf(this);

        /// <summary>
        /// Whether this machine's player owns this entity. Can't be used in simulated code, because it differs between
        /// machines.
        /// </summary>
        public bool isOwner => IdentityHost.IsOwnerOf(this);
#endif

        /// <summary>
        /// Makes <paramref name="player"/> the owner of this entity. The code that gives it reads the new owner at once,
        /// and the rest of the match from the end of the tick. Its children get the same owner, unless the game's
        /// settings have <c>propagateOwnership = false</c>.
        /// </summary>
        public void GiveOwnership(PlayerID player) => throw PlainCSharp.Simulated("SimulatedIdentity.GiveOwnership");

        /// <summary>Removes this entity's owner at the end of the tick, and that of its children with the same owner.</summary>
        public void RemoveOwnership() => throw PlainCSharp.Simulated("SimulatedIdentity.RemoveOwnership");

        /// <summary>
        /// Whether the entity has the component. Start a simulated method with <c>if (!HasComponent&lt;T&gt;())
        /// return;</c> to run it only for entities that have it.
        /// </summary>
#if GODOT
        public bool HasComponent<T>() => PurrGodotBridge.Has<T>(this);

        /// <summary>
        /// The entity's component: the node of a simulated class, or a struct's value. In plain C# it is what this frame
        /// shows, and <c>null</c> or the default if the entity has none.
        /// </summary>
        public T GetComponent<T>() => PurrGodotBridge.TryGet<T>(this, out var component) ? component : default;

        /// <summary>Whether the entity has the component, with it in <paramref name="component"/>.</summary>
        public bool TryGetComponent<T>(out T component) => PurrGodotBridge.TryGet(this, out component);
#else
        public bool HasComponent<T>() => IdentityHost.Has<T>(this);
#endif

        /// <summary>
        /// Adds the component with default values. The code that adds it can use it at once, and the rest of the match
        /// has it from the end of the tick. If the entity already has it, its values are reset.
        /// </summary>
        public T AddComponent<T>() => throw PlainCSharp.Simulated("SimulatedIdentity.AddComponent");

        /// <summary>
        /// Adds the component with these values. The code that adds it can use it at once, and the rest of the match has
        /// it from the end of the tick.
        /// </summary>
        public void AddComponent<T>(T component) where T : IComponent => throw PlainCSharp.Simulated("SimulatedIdentity.AddComponent");

        /// <summary>Removes the component at the end of the tick. Does nothing if the entity doesn't have it.</summary>
        public void RemoveComponent<T>() => throw PlainCSharp.Simulated("SimulatedIdentity.RemoveComponent");

#if GODOT
        /// <summary>Destroys an entity at the end of the tick.</summary>
#else
        /// <summary>
        /// Destroys an entity at the end of the tick. <c>Destroy(this)</c> removes only this component.
        /// </summary>
#endif
        public static void Destroy(Entity entity) => throw PlainCSharp.Simulated("SimulatedIdentity.Destroy");

        /// <summary>
        /// Sends an event to this entity, handled at the end of the tick. To send it to the whole match, use
        /// <c>Match.Send(value)</c>.
        /// </summary>
        public void Send<T>(T value) where T : struct, IEvent => throw PlainCSharp.Simulated("SimulatedIdentity.Send");

        /// <summary>
        /// Runs plain C# once on each machine from simulated code, like <c>View(() => hitSound.Play());</c>. It can use
        /// the engine's objects but can't change the match. It runs as predicted and isn't undone if the prediction was
        /// wrong.
        /// </summary>
        protected void View(Action view) => view?.Invoke();

        /// <summary>
        /// Same as <c>View(() => ...)</c>, but with <c>verified: true</c> it waits until the server confirms the tick.
        /// </summary>
        protected void View(bool verified, Action view) => view?.Invoke();

        /// <summary>
        /// Every entity with <typeparamref name="T"/>, for a <c>foreach</c>: <c>foreach (var enemy in
        /// FindAll&lt;Enemy&gt;())</c>. Add <c>.Parallel()</c> to run the loop on several threads. In plain C# it finds
        /// this frame's component structs, read-only.
        /// </summary>
        protected static Found<T> FindAll<T>() => Match.FindAll<T>();

        /// <summary>
        /// Spawns an entity with these components at the end of the tick: <c>Spawn(new Body { radius = 2 }, new
        /// Ball())</c>.
        /// </summary>
        protected static Entity Spawn<T1>(T1 a) where T1 : IComponent => Match.Spawn(a);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2>(T1 a, T2 b) where T1 : IComponent where T2 : IComponent => Match.Spawn(a, b);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => Match.Spawn(a, b, c);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => Match.Spawn(a, b, c, d);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3, T4, T5>(T1 a, T2 b, T3 c, T4 d, T5 e)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent => Match.Spawn(a, b, c, d, e);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3, T4, T5, T6>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent => Match.Spawn(a, b, c, d, e, f);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3, T4, T5, T6, T7>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent => Match.Spawn(a, b, c, d, e, f, g);
        /// <inheritdoc cref="Spawn{T1}(T1)"/>
        protected static Entity Spawn<T1, T2, T3, T4, T5, T6, T7, T8>(T1 a, T2 b, T3 c, T4 d, T5 e, T6 f, T7 g, T8 h)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent where T5 : IComponent where T6 : IComponent where T7 : IComponent where T8 : IComponent => Match.Spawn(a, b, c, d, e, f, g, h);

        /// <summary>
        /// Spawns an entity with these components at the end of the tick, and sends it only to players who can see
        /// <paramref name="inChunk"/>.
        /// </summary>
        protected static Entity Spawn<T1>(T1 a, Chunk inChunk) where T1 : IComponent => Match.Spawn(a, inChunk);
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        protected static Entity Spawn<T1, T2>(T1 a, T2 b, Chunk inChunk) where T1 : IComponent where T2 : IComponent => Match.Spawn(a, b, inChunk);
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        protected static Entity Spawn<T1, T2, T3>(T1 a, T2 b, T3 c, Chunk inChunk)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent => Match.Spawn(a, b, c, inChunk);
        /// <inheritdoc cref="Spawn{T1}(T1, Chunk)"/>
        protected static Entity Spawn<T1, T2, T3, T4>(T1 a, T2 b, T3 c, T4 d, Chunk inChunk)
            where T1 : IComponent where T2 : IComponent where T3 : IComponent where T4 : IComponent => Match.Spawn(a, b, c, d, inChunk);
#if GODOT

        /// <summary>
        /// Calls <paramref name="handler"/> on this machine each time this entity is sent a <typeparamref name="T"/>. With
        /// <c>verified: true</c> it waits until the server confirms the tick. Remove it with <c>Unsubscribe</c>.
        /// </summary>
        public void Subscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent => PurrGodotBridge.SubscribeEntity<T>(this, handler, verified);

        /// <summary>
        /// Calls <paramref name="handler"/> on this machine each time this entity is sent a <typeparamref name="T"/>,
        /// without the event's values. Remove it with <c>Unsubscribe</c>.
        /// </summary>
        public void Subscribe<T>(Action handler, bool verified = false) where T : struct, IEvent => PurrGodotBridge.SubscribeEntity<T>(this, handler, verified);

        /// <summary>
        /// Stops calling <paramref name="handler"/> for this entity's <typeparamref name="T"/>. Give <c>verified</c> as
        /// you gave it to <c>Subscribe</c>.
        /// </summary>
        public void Unsubscribe<T>(Action<T> handler, bool verified = false) where T : struct, IEvent => PurrGodotBridge.UnsubscribeEntity<T>(this, handler, verified);

        /// <summary>
        /// Stops calling <paramref name="handler"/> for this entity's <typeparamref name="T"/>. Give <c>verified</c> as
        /// you gave it to <c>Subscribe</c>.
        /// </summary>
        public void Unsubscribe<T>(Action handler, bool verified = false) where T : struct, IEvent => PurrGodotBridge.UnsubscribeEntity<T>(this, handler, verified);

        // What the runner calls (addons/purr/runtime/purr_runner.gd)
        public void _PurrSetEntity(long birth, long lineage, bool alive, long ownerId, bool isOwner)
        {
            Entity = new Entity(unchecked((ulong)birth), unchecked((ulong)lineage));
            if (Alive != alive) PurrGodotBridge.Listen(this, alive);
            Alive = alive;
            OwnerId = new PlayerID(unchecked((ulong)ownerId));
            IsOwner = isOwner;
            PurrGodotBridge.OwnersAt++;
        }
        public void _PurrSetField(string name, Variant value) => PurrGodotBridge.SetNodeField(this, name, value);
        public void _PurrSetEntityField(string name, long birth, long lineage, GodotObject target) => PurrGodotBridge.SetNodeEntityField(this, name, birth, lineage, target);
        public void _PurrDispatchViews(bool first = true) => PurrGodotBridge.DispatchNodeViews(this, first);
        public void _PurrDispatchEvent(string eventName, Godot.Collections.Dictionary fields, bool predicted, bool verified)
            => PurrGodotBridge.DispatchNodeEvent(this, eventName, fields, predicted, verified);
        public bool _PurrPlayOnce(int line, Godot.Collections.Array args)
            => PurrGodotBridge.DispatchShownOnce(this, line, args);
#else
        /// <summary>
        /// Spawns the prefab at the end of the tick, and sends it only to players who can see <paramref
        /// name="inChunk"/>.
        /// </summary>
        protected static Entity Spawn(GameObject prefab, Vector3 position, Chunk inChunk) => throw PlainCSharp.Simulated("Match.Spawn");

        /// <summary>
        /// Spawns the prefab at the end of the tick, and sends it only to players who can see <paramref
        /// name="inChunk"/>.
        /// </summary>
        protected static Entity Spawn(GameObject prefab, Vector3 position, Quaternion rotation, Chunk inChunk) => throw PlainCSharp.Simulated("Match.Spawn");
#endif
    }
}
