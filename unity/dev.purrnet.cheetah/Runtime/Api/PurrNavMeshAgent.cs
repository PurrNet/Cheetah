// An agent that walks the match's NavMesh to where simulated code sends it: what Unity's NavMeshAgent is to Unity's navigation,
// for the match's, by the same names and with the same defaults. An object with one is an entity with the Navigation package's
// Agent, which purr unity bakes from this component's fields (compiler/cli/unity_navmeshes.inc) and which moves the object.
// Simulated code reaches it as `GetComponent<PurrNavMeshAgent>()` or through a field the Inspector fills, lowered to that
// component (compiler/csharp/Lowering/Lowerer.Unity.Agents.cs). Plain C# reads the match's through it as the frame has it
// (Runtime/CSharp/PurrAgentsShown.cs); what it writes while the match has the object changes nothing of the match and is said
// once a member, and outside a match sets what the Inspector shows.
//
// purr finds it by its script's GUID (this file's .meta: PURR_NAVMESH_AGENT_GUID in compiler/cli/unity_assets.h), and reads its
// fields by the names Unity's NavMeshAgent saves its own under.

using System;
using System.ComponentModel;
using UnityEngine;
using Component = UnityEngine.Component;

namespace PurrNet.Cheetah
{
    /// <summary>Walks its object over the match's NavMesh to where a [Simulate] method sends it.</summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr NavMesh Agent")]
    public sealed class PurrNavMeshAgent : MonoBehaviour
    {
        [SerializeField] int m_AgentTypeID;
        [SerializeField] float m_BaseOffset;
        [SerializeField] float m_Speed = 3.5f;
        [SerializeField] float m_AngularSpeed = 120f;
        [SerializeField] float m_Acceleration = 8f;
        [SerializeField] float m_StoppingDistance;
        [SerializeField] bool m_AutoBraking = true;
        [SerializeField] bool m_AutoTraverseOffMeshLink = true;
        [SerializeField] float m_Radius = 0.5f;
        [SerializeField] float m_Height = 2f;
        [SerializeField] int m_ObstacleAvoidanceType = 4; // Unity's ObstacleAvoidanceType, which a project without its AI module doesn't have
        [SerializeField, Range(0, 99)] int m_AvoidancePriority = 50;
        [SerializeField] bool m_AutoRepath = true;
        [SerializeField] int m_WalkableMask = -1;
        [SerializeField] bool m_UpdatePosition = true;
        [SerializeField] bool m_UpdateRotation = true;

        [NonSerialized] internal Component Entity; // Its object's PurrEntity, once found (PurrAgentsShown)
        [NonSerialized] string typeShown; // The match's agent type of it, as last read

        void OnEnable() { } // A script with one has its checkbox in the Inspector, which the bake reads

#if UNITY_EDITOR // Unity calls it in the editor alone, and what purr-cs compiles this with has no bounds
        // Added to an object that is drawn, it fits what is drawn, as Unity's does: a capsule stands on the ground, not in it
        void Reset()
        {
            if (!TryGetComponent<Renderer>(out var drawn)) return;
            var bounds = drawn.localBounds;
            if (bounds.size == Vector3.zero) return;
            m_BaseOffset = -bounds.min.y;
            m_Radius = Mathf.Max(0.01f, bounds.extents.x, bounds.extents.z);
            m_Height = Mathf.Max(0.01f, bounds.size.y);
        }
#endif

        void OnValidate()
        {
            m_Speed = Mathf.Max(0f, m_Speed);
            m_AngularSpeed = Mathf.Max(0f, m_AngularSpeed);
            m_Acceleration = Mathf.Max(0f, m_Acceleration);
            m_StoppingDistance = Mathf.Max(0f, m_StoppingDistance);
            m_Radius = Mathf.Max(0.01f, m_Radius);
            m_Height = Mathf.Max(0.01f, m_Height);
            m_ObstacleAvoidanceType = Mathf.Clamp(m_ObstacleAvoidanceType, 0, 4);
            m_AvoidancePriority = Mathf.Clamp(m_AvoidancePriority, 0, 99);
        }

        // The match's agent of this object, where the object shows an entity of the running game that has one
        bool Shown(out IdentityAgent agent)
        {
            agent = default;
            var host = IdentityHost.Current;
            return host != null && host.Agent(this, out agent);
        }

        bool Kept(string member, bool call = true) => PurrKept.Kept(this, "PurrNavMeshAgent", member, call, "the match moves");

        void Set<T>(ref T field, T value, string member)
        {
            if (!Kept(member, false)) field = value;
        }

        /// <summary>Whether it walks. Turned off, it forgets where it was going.</summary>
        public new bool enabled { get => Shown(out var a) ? a.Enabled : base.enabled; set { if (!Kept("enabled", false)) base.enabled = value; } }

        /// <summary>The fastest it walks, in meters per second.</summary>
        public float speed { get => Shown(out var a) ? a.Speed : m_Speed; set => Set(ref m_Speed, value, "speed"); }
        /// <summary>The fastest it turns, in degrees per second.</summary>
        public float angularSpeed { get => Shown(out var a) ? a.AngularSpeed : m_AngularSpeed; set => Set(ref m_AngularSpeed, value, "angularSpeed"); }
        /// <summary>How fast it gains and loses speed, in meters per second each second.</summary>
        public float acceleration { get => Shown(out var a) ? a.Acceleration : m_Acceleration; set => Set(ref m_Acceleration, value, "acceleration"); }
        /// <summary>With this much of its path left it begins to stop, so it comes to stand within it.</summary>
        public float stoppingDistance { get => Shown(out var a) ? a.StoppingDistance : m_StoppingDistance; set => Set(ref m_StoppingDistance, value, "stoppingDistance"); }
        /// <summary>Whether it slows down as it comes to the destination.</summary>
        public bool autoBraking { get => Shown(out var a) ? a.AutoBraking : m_AutoBraking; set => Set(ref m_AutoBraking, value, "autoBraking"); }
        /// <summary>How far above the ground the object's own place is.</summary>
        public float baseOffset { get => Shown(out var a) ? a.BaseOffset : m_BaseOffset; set => Set(ref m_BaseOffset, value, "baseOffset"); }
        /// <summary>How wide it is to other agents, from its middle, and how near a corner of its path it comes before it turns to the next.</summary>
        public float radius { get => Shown(out var a) ? a.Radius : m_Radius; set => Set(ref m_Radius, value, "radius"); }
        /// <summary>
        /// How tall it is: agents one above the other don't go around each other. It's put on ground up to four times as far off
        /// as this, and 8 meters at least.
        /// </summary>
        public float height { get => Shown(out var a) ? a.Height : m_Height; set => Set(ref m_Height, value, "height"); }
#if PURR_UNITY_AI
        /// <summary>
        /// How well it goes around other agents and obstacles. A lower quality minds fewer of those near it. With
        /// NoObstacleAvoidance it goes straight on, and is only kept from standing in them.
        /// </summary>
        public UnityEngine.AI.ObstacleAvoidanceType obstacleAvoidanceType
        {
            get => (UnityEngine.AI.ObstacleAvoidanceType)(Shown(out var a) ? a.Avoidance : m_ObstacleAvoidanceType);
            set => Set(ref m_ObstacleAvoidanceType, (int)value, "obstacleAvoidanceType");
        }
#endif
        /// <summary>
        /// Who goes around whom, from 0, who matters most, to 99: it doesn't go around agents with a higher number, and they go
        /// all the way around it.
        /// </summary>
        public int avoidancePriority { get => Shown(out var a) ? a.Priority : m_AvoidancePriority; set => Set(ref m_AvoidancePriority, Mathf.Clamp(value, 0, 99), "avoidancePriority"); }
        /// <summary>
        /// Whether it finds a new path when the ground its path leads over changes, as when a carving obstacle shuts the way. Off,
        /// it walks the path it has: see <see cref="isPathStale"/>.
        /// </summary>
        public bool autoRepath { get => Shown(out var a) ? a.AutoRepath : m_AutoRepath; set => Set(ref m_AutoRepath, value, "autoRepath"); }
        /// <summary>The areas it walks, a bit each: <c>1 &lt;&lt; 3</c> is the fourth of the Navigation window's.</summary>
        public int areaMask { get => Shown(out var a) ? a.AreaMask : m_WalkableMask; set => Set(ref m_WalkableMask, value, "areaMask"); }
        /// <summary>
        /// Whose NavMeshes it walks, by the agent type's name in the Navigation window. Empty is the window's first, Humanoid.
        /// </summary>
        public string agentType
        {
            get => IdentityHost.Current?.AgentType(this, typeShown) is string shown ? typeShown = shown : TypeName(m_AgentTypeID);
            set { if (!Kept("agentType", false)) m_AgentTypeID = TypeNumber(value); }
        }
        /// <summary>
        /// Whether it goes over NavMesh Links by itself, in a straight line at its own speed. Off, it stops where a link begins, and
        /// simulated code takes it over: move the object, then call <see cref="CompleteOffMeshLink"/>.
        /// </summary>
        public bool autoTraverseOffMeshLink { get => Shown(out var a) ? a.CrossesLinks : m_AutoTraverseOffMeshLink; set => Set(ref m_AutoTraverseOffMeshLink, value, "autoTraverseOffMeshLink"); }
        internal bool CrossesAsSaved => m_AutoTraverseOffMeshLink; // (which a game with no link says nothing of)
        /// <summary>Whether it moves the object. Off, simulated code moves it, by <see cref="nextPosition"/>.</summary>
        public bool updatePosition { get => Shown(out var a) ? a.UpdatePosition : m_UpdatePosition; set => Set(ref m_UpdatePosition, value, "updatePosition"); }
        /// <summary>Whether it turns the object the way it walks.</summary>
        public bool updateRotation { get => Shown(out var a) ? a.UpdateRotation : m_UpdateRotation; set => Set(ref m_UpdateRotation, value, "updateRotation"); }

        /// <summary>
        /// Where it's going: the point of the ground nearest what it was given, or as near that as its path comes. Where it
        /// stands with nowhere to go.
        /// </summary>
        public Vector3 destination { get => Shown(out var a) ? a.Destination : transform.position; set => Kept("destination", false); }
        /// <summary>How far it has to go along its path. Infinity where no way leads there, or there's no ground under it.</summary>
        public float remainingDistance => Shown(out var a) ? a.Remaining : 0;
        /// <summary>Whether it has a path to walk.</summary>
        public bool hasPath => Shown(out var a) && a.HasPath;
        /// <summary>Always false: a path is found in the tick that asks for it.</summary>
        public bool pathPending => false;
        /// <summary>
        /// Whether what's cut in the ground has changed since its path was found, so that something is on the path, or there may
        /// be a way where there was none. With <see cref="autoRepath"/> a new one is found by itself, most often in the same tick.
        /// </summary>
        public bool isPathStale => Shown(out var a) && a.PathStale;
        /// <summary>Whether its path leads all the way, as near as can be walked, or nowhere.</summary>
        public Navigation.PathStatus pathStatus => Shown(out var a) ? a.Status : Navigation.PathStatus.Complete;
        /// <summary>What's left of its path: where it stands, then each corner up to the end. Without a path, only where it stands.</summary>
        public Vector3[] corners => IdentityHost.Current?.AgentCorners(this) ?? Array.Empty<Vector3>();
        /// <summary>Whether it stays where it is and keeps its path.</summary>
        public bool isStopped { get => Shown(out var a) && a.Stopped; set => Kept("isStopped", false); }
        /// <summary>Whether it stands on the match's NavMesh.</summary>
        public bool isOnNavMesh => Shown(out var a) && a.OnNavMesh;
        /// <summary>How fast it walks and where to.</summary>
        public Vector3 velocity { get => Shown(out var a) ? a.Velocity : default; set => Kept("velocity", false); }
        /// <summary>How it would walk if it could gain speed at once: along its path, and around other agents.</summary>
        public Vector3 desiredVelocity => Shown(out var a) ? a.DesiredVelocity : default;
        /// <summary>The corner of its path it walks to now.</summary>
        public Vector3 steeringTarget => Shown(out var a) ? a.SteeringTarget : transform.position;
        /// <summary>
        /// Where it moves the object: on the ground, and its base offset above it. Set, it's put on the ground nearest that and
        /// goes on from there.
        /// </summary>
        public Vector3 nextPosition { get => Shown(out var a) ? a.Position : transform.position; set => Kept("nextPosition", false); }
        /// <summary>Where its path ends.</summary>
        public Vector3 pathEndPosition => Shown(out var a) ? a.PathEnd : transform.position;

        /// <summary>Whether it's on a NavMesh Link, going over it or waiting to be taken over.</summary>
        public bool isOnOffMeshLink => Shown(out var a) && a.OnLink;
        /// <summary>The link it's on. Not <see cref="Navigation.OffMeshLinkData.valid"/> where it's on none.</summary>
        public Navigation.OffMeshLinkData currentOffMeshLinkData => IdentityHost.Current?.AgentLink(this, false) ?? default;
        /// <summary>The next link on its path. Not <see cref="Navigation.OffMeshLinkData.valid"/> where there's none.</summary>
        public Navigation.OffMeshLinkData nextOffMeshLinkData => IdentityHost.Current?.AgentLink(this, true) ?? default;

        /// <summary>Sends it to the point of the ground nearest <paramref name="target"/>. False where no way leads there.</summary>
        public bool SetDestination(Vector3 target) { Kept("SetDestination"); return false; }
        /// <summary>Takes its path away, so it stops.</summary>
        public void ResetPath() => Kept("ResetPath");
        /// <summary>Puts it on the ground nearest <paramref name="newPosition"/> at once, with no path. False where there's none.</summary>
        public bool Warp(Vector3 newPosition) { Kept("Warp"); return false; }
        /// <summary>Moves it by <paramref name="offset"/> along the ground, as far as that goes.</summary>
        public void Move(Vector3 offset) => Kept("Move");
        /// <summary>
        /// Takes it off the link it's on, onto the ground at the link's end, and it walks on. For one with
        /// <see cref="autoTraverseOffMeshLink"/> off, once the code has brought it over.
        /// </summary>
        public void CompleteOffMeshLink() => Kept("CompleteOffMeshLink");
        /// <summary>Closes the link it's on to every agent, or opens it again. This one still finishes its way over.</summary>
        public void ActivateCurrentOffMeshLink(bool activated) => Kept("ActivateCurrentOffMeshLink");

        // ---- What Unity's has and the match's doesn't, each with what to write ----

        [Obsolete("Its object always stands upright. Remove this line.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool updateUpAxis { get => false; set { } }
        [Obsolete("Use isOnNavMesh for whether it stands on a NavMesh.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public UnityEngine.Object navMeshOwner => null;
        [Obsolete("Use agentType, the agent type's name in the Navigation window.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public int agentTypeID { get => 0; set { } }
        [Obsolete("Use `corners` for the path's corners and `pathStatus` for its status. SetDestination gives it a path, and ResetPath takes it away.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public object path { get => null; set { } }
        [Obsolete("Use SetDestination, which finds the path in the same tick.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool SetPath(object path) => false;
        [Obsolete("Use `Navigation.FindPath(agent.nextPosition, target, corners)`, with a List<Vector3> for the corners.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool CalculatePath(Vector3 targetPosition, object path) => false;
        [Obsolete("Use `Navigation.Raycast(agent.nextPosition, target, out var hit)`.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool Raycast<T>(Vector3 targetPosition, out T hit) { hit = default; return false; }
        [Obsolete("Use `Navigation.Raycast(agent.nextPosition, target, out var hit)`, which finds the edge on the way to a point.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool FindClosestEdge<T>(out T hit) { hit = default; return false; }
        [Obsolete("Use `corners`, its path's corners in order.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public bool SamplePathPosition<T>(int areaMask, float maxDistance, out T hit) { hit = default; return false; }
        [Obsolete("What an area costs is set in the Navigation window, for every agent. To keep an agent out of an area, use areaMask.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public void SetAreaCost(int areaIndex, float areaCost) { }
        [Obsolete("What an area costs is set in the Navigation window, for every agent.", true), EditorBrowsable(EditorBrowsableState.Never)]
        public float GetAreaCost(int areaIndex) => 1;

        // An agent type by its number in the project's settings, and the number of one by its name, where the project has
        // Unity's AI module. The window's first is ""
#if PURR_UNITY_AI
        static int First => UnityEngine.AI.NavMesh.GetSettingsCount() > 0 ? UnityEngine.AI.NavMesh.GetSettingsByIndex(0).agentTypeID : 0;

        static string TypeName(int id) => id == First ? "" : UnityEngine.AI.NavMesh.GetSettingsNameFromID(id);

        static int TypeNumber(string name)
        {
            if (string.IsNullOrEmpty(name)) return First;
            var known = "";
            for (var i = 0; i < UnityEngine.AI.NavMesh.GetSettingsCount(); i++)
            {
                var id = UnityEngine.AI.NavMesh.GetSettingsByIndex(i).agentTypeID;
                var its = UnityEngine.AI.NavMesh.GetSettingsNameFromID(id);
                if (its == name) return id;
                known += (i > 0 ? ", " : "") + '"' + its + '"';
            }
            throw new ArgumentException($"The Navigation window has no agent type \"{name}\", so agentType can't be set to it. It has {known}.");
        }
#else
        static string TypeName(int id) => "";
        static int TypeNumber(string name) => string.IsNullOrEmpty(name) ? 0
            : throw new ArgumentException($"There is no agent type \"{name}\" to set agentType to: the project doesn't have Unity's AI module. Turn it on in the Package Manager, under Built-in.");
#endif
    }

    // What the match has of an agent, as plain C# reads it through its PurrNavMeshAgent: the Navigation package's Agent as the
    // frame has it, its places in the world
    internal struct IdentityAgent
    {
        internal bool Enabled, AutoBraking, UpdatePosition, UpdateRotation, HasPath, Stopped, OnNavMesh, AutoRepath, PathStale, CrossesLinks, OnLink;
        internal float Speed, AngularSpeed, Acceleration, StoppingDistance, BaseOffset, Radius, Height, Remaining;
        internal int AreaMask, Avoidance, Priority;
        internal Navigation.PathStatus Status;
        internal Vector3 Velocity, DesiredVelocity, Destination, SteeringTarget, Position, PathEnd;
    }

    internal abstract partial class IdentityHost
    {
        // The match's agent of the object `of` (a PurrNavMeshAgent) is on, where that object shows an entity that has one
        internal virtual bool Agent(Component of, out IdentityAgent agent)
        {
            agent = default;
            return false;
        }

        // ...its agent type (`had` itself where it's that still), and what's left of its path: null for no such agent
        internal virtual string AgentType(Component of, string had) => null;
        internal virtual Vector3[] AgentCorners(Component of) => null;

        // ...and the link it's on, or the next one on its path
        internal virtual Navigation.OffMeshLinkData AgentLink(Component of, bool next) => default;

        // Whether agents may go into that
        internal virtual bool LinkOpen(in Navigation.OffMeshLinkData link) => false;

        // Whether one of the match's agents is on `link`, one of Unity's components: false where that's none of the match's
        internal virtual bool LinkOccupied(Component link, out bool occupied) => occupied = false;
    }

    public static partial class Identities
    {
        /// <summary>
        /// This agent as it was at the start of the tick: <c>fast = target.Previous().speed;</c>. Reading it doesn't wait
        /// for the methods of the tick that change the agent, and it can't be changed.
        /// </summary>
        public static PurrNavMeshAgent Previous(this PurrNavMeshAgent agent) => throw PlainCSharp.Simulated("PurrNavMeshAgent.Previous");

#if PURR_UNITY_AI
        /// <summary>
        /// This obstacle as it was at the start of the tick: <c>shut = gate.Previous().enabled;</c>. Reading it doesn't wait for
        /// the methods of the tick that change it, and it can't be changed.
        /// </summary>
        public static UnityEngine.AI.NavMeshObstacle Previous(this UnityEngine.AI.NavMeshObstacle obstacle) => throw PlainCSharp.Simulated("NavMeshObstacle.Previous");
#endif

#if PURR_UNITY_TILEMAP
        /// <summary>
        /// This tilemap as it was at the start of the tick: <c>was = ground.Previous().HasTile(cell);</c>. Reading it doesn't wait
        /// for the methods of the tick that change its tiles, and it can't be changed.
        /// </summary>
        public static UnityEngine.Tilemaps.Tilemap Previous(this UnityEngine.Tilemaps.Tilemap map) => throw PlainCSharp.Simulated("Tilemap.Previous");
#endif
    }
}
