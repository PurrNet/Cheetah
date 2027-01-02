using System;
using System.Collections.Generic;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // A Purr component on a PurrEntity: its type's Purr name (Combat.Health) and the
    // fields it sets, as a Purr literal's ("health = 10, color = Color(1, 0, 0)").
    // Fields it doesn't name keep their defaults. In a prefab instance, the fields
    // the instance sets go over its prefab's, field by field.
    [Serializable]
    public struct PurrAuthoredComponent
    {
        public string type;
        public string values;
    }

    // Authors and shows a Purr entity. The runtime binding is absent until a match shows it here.
    // Makes the GameObject a Purr entity of its prefab or scene: `purr unity`
    // reads the prefabs and scenes holding these straight from their files
    // (Force Text serialization) and makes each a Purr prefab named after its
    // file, the GameObject's Transform Purr's, and its components these. Entity
    // fields name other entities as `@n`, `references[n]` being the GameObject
    // whose entity is meant.
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Entity")]
    [Icon(PurrIcon.Entity)]
    public sealed class PurrEntity : MonoBehaviour
    {
        public List<PurrAuthoredComponent> components = new List<PurrAuthoredComponent>();
        public List<GameObject> references = new List<GameObject>();

        public PurrRunner runner { get; internal set; }
        public PurrEntityRow entity { get; internal set; }
        internal int Row = -1; // Among the packet's entities, this frame; -1 once it's gone
        internal bool Seen;
        internal int PlacedAt = -1; // The frame it was last placed in
        // The game's simulated classes on this GameObject while it shows a match entity (a SimulatedIdentity[], which
        // this assembly doesn't know: PurrIdentities sets it and reads it), null for an object with none
        [NonSerialized] internal object Identities;
        // The PurrRigidbody, PurrRigidbody2D, PurrWheelCollider, PurrCar, PurrAnimator, PurrNavMeshAgent or character controller on it that a simulated
        // class's field named, and another of them beside it, as a body on one wheel has (PurrIdentities.BodyOn)
        [NonSerialized] internal Component Body, Beside;
        // A GameObject of a scene, or inside a prefab's instance, that an entity of its UnityEngine.Source shows through:
        // hidden while its entity's gone, rather than destroyed, and left where its file has it in Unity's hierarchy until
        // the match gives its entity another parent (PurrRunner.Parents.cs)
        internal bool Authored;
        // An Authored object whose entity stayed as its scene went (Scene.Keep: simulated code's DontDestroyOnLoad), moved
        // to Unity's DontDestroyOnLoad (PurrRunner.KeepStaying), or to the scene the match moved it to (Scene.Move):
        // destroyed as its entity goes, its scene's copy being gone
        internal bool KeptAcross;
        // What it was made for: its entity's UnityEngine.Source (-1: none), and the prefab it's an instance of (null: a scene's)
        internal int SourceAsset = -1, SourceNode = -1;
        [NonSerialized] internal PurrUnityMap SourceMap; // ...the map whose numbers those are (PurrRunner.SourceIn)
        [NonSerialized] internal string Path; // An Authored object's, in its prefab or scene (PurrRunner.Repair.cs)
        [NonSerialized] internal UnityEngine.SceneManagement.Scene FromScene; // ...and the scene a scene's object is of, wherever it is now
        internal GameObject MadeFrom;
        [NonSerialized] internal int Rule = -1; // The runner's view rule that made it, by its place among them (PurrRunner.RuleFor)
        // Made for an entity this frame and still asleep (inactive), until the runner has placed it (PurrRunner.Wake)
        internal bool Waking;
        // The simulation wrote the GameObject's Transform (its entity had Purr's Transform), and where it was before
        // the first write: its prefab's or its scene's own placement under its parent. Put back as the GameObject is
        // let go, so the next entity it shows, if that has no Transform, is where Unity's files put it.
        internal bool Moved;
        internal Vector3 HomeAt, HomeSize;
        internal Quaternion HomeTurn;
        // An Authored object the match put under another parent than its file's (PurrRunner.Parents.cs), and where its
        // file has it in Unity's hierarchy: its parent there (none, where HomeTop says it was at the top of HomeScene),
        // its place among that one's children, and the prefab's instance it is a part of (null for a scene's object).
        // [NonSerialized]: a copy of the object, made by a script's Instantiate, is nobody's stray
        [NonSerialized] internal bool Strayed, HomeTop;
        [NonSerialized] internal Transform HomeParent, HomeInstance;
        [NonSerialized] internal int HomePlace;
        [NonSerialized] internal UnityEngine.SceneManagement.Scene HomeScene;
        // Where the runner last put the GameObject for its entity, as a child of its parent entity's object (or at the
        // root): under which entity's object, whether its entity had a Transform, and that Transform. A frame whose
        // packet has the same asks Unity nothing of the object, and one with another Transform writes it without
        // reading what is there (PurrRunner.Place). False until the runner has placed it so, and once it is let go.
        internal bool Placed, PlacedRow;
        // A plain GameObject, with nothing of the match on it, that is an entity for what the game's code asks of it
        // (PurrRunner.Plain.cs): whether the match has it where its file does, so that where it is stays Unity's side's to
        // say; whether the match ever had it elsewhere, which the runner then writes as any; and whether the runner hid it
        [NonSerialized] internal bool Plain, PlainStill, PlainMoved, PlainHidden;
        // The plain GameObject it is in that the runner leaves alone, as the runner asks it (PurrRunner.PlainStand), and its
        // place in that one's list; null under any other
        [NonSerialized] internal PurrRunner.PlainStand Stand;
        [NonSerialized] internal int StandAt;
        // Its Transform is the package's to set each frame, not its entity's: a bone of a PurrAnimator above it
        // (PurrAnimatorsShown), or the mesh of a wheel (PurrWheelsShown). This can change without moving the entity in
        // the packet.
        bool posed;
        internal bool Posed
        {
            get => posed;
            set
            {
                posed = value;
                if (value && JobAt >= 0 && runner != null) runner.RecheckJobViews = true;
            }
        }
        internal PurrEntity PlacedUnder;
        // The match's scene it was last placed at the top of, where the game moves objects between scenes (PurrRunner.AtTop)
        internal PurrEntityId PlacedIn;
        internal Vector3 PlacedPosition, PlacedSize;
        internal Quaternion PlacedTurn;
        [NonSerialized] internal Transform Self; // Its own Transform, asked of Unity once (PurrRunner.Place)
        // Where it is in the array of objects a job writes (PurrRunner.Jobs.cs), or -1: while it is there, what was
        // last written to it is the row the runner kept, not PlacedPosition, PlacedTurn and PlacedSize
        [NonSerialized] internal int JobAt = -1;
        // The runner set the GameObject's layer to its entity's (simulated code set `gameObject.layer`), and the layer
        // its prefab or its scene gave it, put back as it is let go (PurrRunner.Layers.cs)
        internal bool LayerMoved;
        internal int HomeLayer;
        // The layer the match last had it on, -1 for none yet: written where the match has another, so one that code
        // outside the simulation set stands until then
        [NonSerialized] internal int LayerGiven = -1;
        [NonSerialized] internal GameObject Object; // Its GameObject, asked of Unity once (PurrRunner.LayerPlaced)
        // Whether the runner has put the GameObject on or off for its entity since it was made for it, and the
        // entity's own flag as it last did: a GameObject that differs from an entity whose flag stayed was turned by
        // code outside the simulation, said once (PurrRunner.Active.cs, ActivePlaced)
        internal bool ActiveKnown, ActiveWas;
        // It or an object under it has a collider the runner's physics mirror keeps where the match has it
        // (PurrRunner.Physics.cs)
        internal bool Collides;
        // ...a 2D collider (PurrRunner.Physics2D.cs)
        internal bool Collides2D;
        // Its colliders, 3D and 2D, as the mirror has what code did to them; null until it looks (PurrRunner.Colliders.cs)
        internal PurrMirrored Mirrored, Mirrored2D;
#if PURR_UNITY_AI
        [NonSerialized] internal PurrObstacleShown Obstacle; // Its NavMeshObstacle, where its entity has one; null until it's looked for (PurrRunner.Obstacles.cs)
        [NonSerialized] internal PurrLinkShown[] Links; // ...and its NavMesh Links, in the Inspector's order (PurrRunner.Links.cs)
#endif
#if PURR_UNITY_TILEMAP
        [NonSerialized] internal PurrTilesShown Tiles; // ...and its Tilemap (PurrRunner.Tiles.cs)
#endif

        public bool mine => entity.mine;

        // Whether it shows one of this machine's local entities (a view rule's), not the match's: all of its components
        // are this machine's, which Set writes whole; no command goes to it, and no match event is sent to it. Mine is
        // false, as no player owns one.
        public bool local => entity.local;

        // Whether it shows an entity of this frame's packet (false once the entity's gone)
        public bool showing => runner != null && Row >= 0;

        // Whether the entity has `T`'s component this frame. Asking, as TryGet and Get do, reads `T` from the match from
        // then on: the first time, the frame's packet is written again with it.
        public bool Has<T>()
        {
            return runner != null && Row >= 0 && runner.Has<T>(Row);
        }

        // `T`'s component of the entity this frame, or false (and `value` zero) without one. A value holding text,
        // lists, maps, sets or grids (a data struct of dev.purrnet.cheetah.generated's) has the ones the last read here had, filled
        // again: reading every frame makes nothing new, and what a script keeps changes with the match, so copy what
        // should outlast the frame.
        public bool TryGet<T>(out T value)
        {
            value = default;
            if (runner == null || Row < 0) return false;
            if (!PurrValue<T>.Holds) return runner.Find(Row, ref value);
            kept ??= new Dictionary<Type, object>();
            if (!kept.TryGetValue(typeof(T), out var held)) kept[typeof(T)] = held = new PurrKept<T>();
            var last = (PurrKept<T>)held;
            if (!runner.Find(Row, ref last.Value)) return false;
            value = last.Value;
            return true;
        }

        Dictionary<Type, object> kept; // Of PurrKept<T>: the last value of each type read here that holds references

        // ...or zero without one.
        public T Get<T>()
        {
            TryGet<T>(out var value);
            return value;
        }

        // Writes the entity's component `T` as local code would: its local fields ([Local]) from `value`, this machine's,
        // which Purr's views see from the next frame and Get reads from now on. Its match fields are the match's, which
        // change through commands: a value one of whose match fields isn't what the match has is refused whole, its
        // local fields too. A local entity's component (Local) is this machine's whole, and written whole. `T` is a data
        // struct of dev.purrnet.cheetah.generated's (PurrNet.Cheetah.Game.Ball) or a struct of the game's own C# with [Local] fields (any struct of
        // its, for a local entity). False where nothing was written, saying why in the Console the first time this Play.
        public bool Set<T>(T value)
        {
            if (runner == null || Row < 0)
            {
                if (PurrRunner.FirstRefusal(typeof(T), PurrRunner.NoEntity))
                {
                    Debug.LogError($"Purr: {name} has no entity this frame, so Set<{typeof(T).Name}> wrote nothing.", this);
                }
                return false;
            }
            return runner.SetComponent(this, Row, entity.Key, value);
        }

        public string Text(uint handle)
        {
            return runner != null ? runner.packet.Text(handle) : string.Empty;
        }

        readonly Dictionary<Type, PurrHearing> hearing = new Dictionary<Type, PurrHearing>();
        readonly Dictionary<Type, PurrHearing> hearingVerified = new Dictionary<Type, PurrHearing>();

        // What hears the match's event `T` sent to this entity, as PurrRunner.On and OnVerified hear every one: a
        // PurrEvent of purr's C#, or a struct the game's C# declares.
        public void On<T>(Action<T> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearing, heard, true);
        }

        public void OnVerified<T>(Action<T> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.ListenVerified<T>(hearingVerified, heard);
        }

        public void Off<T>(Action<T> heard)
        {
            PurrHearing.Listen(hearing, heard, false);
        }

        public void OffVerified<T>(Action<T> heard)
        {
            PurrHearing.Listen(hearingVerified, heard, false);
        }

        // ...each with what was heard of it beside it (PurrRunner.On's)
        public void On<T>(Action<T, PurrEventInfo> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.Listen(hearing, heard, true);
        }

        public void OnVerified<T>(Action<T, PurrEventInfo> heard)
        {
            PurrTypes.ValueEvent<T>();
            PurrHearing.ListenVerified<T>(hearingVerified, heard);
        }

        public void Off<T>(Action<T, PurrEventInfo> heard)
        {
            PurrHearing.Listen(hearing, heard, false);
        }

        public void OffVerified<T>(Action<T, PurrEventInfo> heard)
        {
            PurrHearing.Listen(hearingVerified, heard, false);
        }

        void OnDestroy()
        {
            PurrHearing.Forget(hearing);
            PurrHearing.Forget(hearingVerified);
            // Destroyed while it shows an entity (by a script, or with its scene): the runner looks for each entity's
            // GameObject again. One the runner itself lets go of shows none by now.
            if (runner != null) runner.ViewLost();
        }

        // Turned on or off while it shows an entity, itself or with an object above it: the runner looks at it once
        // more, where it otherwise looks only at an object whose entity's flag changed (PurrRunner.Active.cs)
        internal bool ActiveAsked;

        void OnEnable()
        {
            if (runner != null) runner.ActiveTurned(this);
            if (Stand != null) Stand.Stirred = true; // (Unity says nothing of a new parent to one that is off)
        }

        // Something gave it, or an object above it, another parent in Unity
        void OnTransformParentChanged()
        {
            if (Stand != null) Stand.Stirred = true;
        }

        void OnDisable()
        {
            if (runner != null) runner.ActiveTurned(this);
        }

        // Whether anything here hears events of `kind`, as predicted or once verified
        internal bool Hears(Type kind, bool verified)
        {
            return PurrHearing.Hears(verified ? hearingVerified : hearing, kind);
        }

        internal void Hear(Type kind, PurrEvent e, in PurrEventInfo told)
        {
            PurrHearing.Tell(e.Verified ? hearingVerified : hearing, kind, e, told, this);
        }

        // An event as its struct (a data struct of dev.purrnet.cheetah.generated's, or the game's own C#'s)
        internal void HearValue(Type kind, object value, in PurrEventInfo told)
        {
            PurrHearing.Tell(told.verified ? hearingVerified : hearing, kind, value, told, this);
        }

        // The GameObject's Purr components, which the runner writes its entity's values into each frame: found once as
        // it starts showing an entity, then kept, so no frame looks through the GameObject for them.
        PurrComponent[] live = Array.Empty<PurrComponent>();
        Type[] liveKinds = Array.Empty<Type>();
        internal int LiveCount;
        internal int LiveSeen;     // How many of them the entity had in frame LiveSeenAt
        internal int LiveSeenAt = -1;
        // How many of them are of types the packet doesn't carry (nothing enabled reads them, and no script asked), as
        // of the runner's LiveUnreadAt'th set of what's read: those stay as they are, the entity's or not
        internal int LiveUnread;
        internal int LiveUnreadAt = -1;
        // The runner that goes through it each frame for a component its entity lost: one that holds a component
        [NonSerialized] internal PurrRunner LiveListed;
        // Its component that makes the entity a part of another's body, if it has one: where its shapes are is asked of
        // it each frame (PurrParts)
        internal IPurrPart Part;
        static readonly List<PurrComponent> found = new List<PurrComponent>();

        internal PurrComponent LiveAt(int i) => live[i];

        // Finds the Purr components the GameObject has now: those authored on it, or left by the entity it showed last.
        internal void CollectLive()
        {
            LiveCount = 0;
            Part = null;
            GetComponents(found);
            foreach (var component in found) AddLive(component, component.GetType());
            found.Clear();
        }

        void AddLive(PurrComponent component, Type kind)
        {
            if (LiveCount == live.Length)
            {
                Array.Resize(ref live, Math.Max(4, LiveCount * 2));
                Array.Resize(ref liveKinds, live.Length);
            }
            live[LiveCount] = component;
            liveKinds[LiveCount] = kind;
            LiveCount++;
            LiveUnreadAt = -1;
            component.LiveRun = 0; // Written whole for the entity shown from here, whatever the last one left
            if (runner != null) runner.LiveHeld(this); // Gone through each frame from here (PurrRunner.Live)
            component.Beside = this;
            if (component is IPurrPart part) Part = part;
        }

        // Takes `live[i]` out of what's kept
        void Forget(int i)
        {
            if (ReferenceEquals(live[i], Part)) Part = null;
            live[i].Beside = null; // No row's any more (PurrRunner.LiveOf)
            live[i] = live[LiveCount - 1];
            liveKinds[i] = liveKinds[LiveCount - 1];
            live[--LiveCount] = null;
            LiveUnreadAt = -1;
        }

        // Counts the components of types the packet doesn't carry, for the runner's `serial`th set of what's read
        internal void CountUnread(PurrRunner runner, int serial)
        {
            LiveUnread = 0;
            for (var i = 0; i < LiveCount; i++)
            {
                if (!runner.Carries(liveKinds[i])) LiveUnread++;
            }
            LiveUnreadAt = serial;
        }

        // Its component of `kind`, added where it has none.
        internal PurrComponent Live(Type kind)
        {
            for (var i = 0; i < LiveCount; i++)
            {
                if (liveKinds[i] != kind) continue;
                if (live[i] != null) return live[i];
                // Something else destroyed it: forgotten, and added again
                Forget(i);
                break;
            }
            // One a script added since is taken as it is: a GameObject has one of each
            var added = (PurrComponent)(TryGetComponent(kind, out var had) ? had : gameObject.AddComponent(kind));
            if (added != null) AddLive(added, kind);
            return added;
        }

        // Destroys the components the entity didn't have in frame `frame`: it lost them, or never had what was authored.
        // One of a type the packet doesn't carry stays: whether the entity has it isn't known.
        internal void DropStale(int frame, PurrRunner runner)
        {
            for (var i = LiveCount - 1; i >= 0; i--)
            {
                if (live[i] != null && (live[i].LiveFrame == frame || !runner.Carries(liveKinds[i]))) continue;
                if (live[i] != null) Destroy(live[i]);
                Forget(i);
            }
        }
    }
}
