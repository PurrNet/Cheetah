// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Deterministic navigation in simulated code: the NavMeshes baked in the editor (`Navigation.FindPath`), and those code
// makes (`Navigation.NavMesh`). Lowers to packages/navigation.

using System.Collections.Generic;
#if GODOT
using Godot;
using Shown = Godot.Node; // What an object the match shows is, as a reference to its class is one
#else
using UnityEngine;
using Shown = PurrNet.Cheetah.SimulatedIdentity;
#endif

namespace PurrNet.Cheetah
{
    /// <summary>Finds paths for AI in simulated code, the same on every machine.</summary>
    public static class Navigation
    {
        /// <summary>How far a path goes.</summary>
        public enum PathStatus
        {
            /// <summary>All the way to the end.</summary>
            Complete = 0,

            /// <summary>To the nearest point that can be walked to, as the end can't be.</summary>
            Partial = 1,

            /// <summary>Nowhere: there is no ground to walk on.</summary>
            Invalid = 2,
        }

#if GODOT
        /// <summary>
        /// The path from <paramref name="from"/> to <paramref name="to"/> over the navigation meshes baked in the match's
        /// scenes and the <see cref="NavigationLink3D"/>s between them, as its corners: both ends are in it, each at the nearest
        /// walkable point. Every machine finds the same path.
        /// <see cref="PathStatus.Partial"/> leads as near as can be walked.
        /// </summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
        /// <summary>The path from <paramref name="from"/> to <paramref name="to"/> through the regions with a navigation layer in <paramref name="mask"/> alone, as its corners.</summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
#else
        /// <summary>
        /// The path from <paramref name="from"/> to <paramref name="to"/> over the NavMeshes baked in the match's scenes, as
        /// its corners: both ends are in it, each at the nearest walkable point. Every machine finds the same path.
        /// <see cref="PathStatus.Partial"/> leads as near as can be walked.
        /// </summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
        /// <summary>The path from <paramref name="from"/> to <paramref name="to"/> through the areas in <paramref name="mask"/> alone, as its corners: <c>1 &lt;&lt; 3</c> is the fourth of the Navigation window's.</summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
#endif

        /// <summary>The walkable point nearest <paramref name="p"/>. False where the match has no baked ground to walk.</summary>
        public static bool Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.Nearest");

        /// <summary>
        /// The walkable point nearest <paramref name="p"/>, in the areas in <paramref name="mask"/> alone. False where
        /// there is none.
        /// </summary>
        public static bool Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.Nearest");

        /// <summary>
        /// Whether something stops a straight walk along the ground from <paramref name="from"/> to <paramref name="to"/>, and
        /// where: the edge of what's walkable. Where nothing does, <paramref name="hit"/> is the end.
        /// </summary>
        public static bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.Raycast");

        /// <summary>
        /// Whether something stops a straight walk along the ground, in the areas in <paramref name="mask"/> alone, and
        /// where.
        /// </summary>
        public static bool Raycast(Vector3 from, Vector3 to, int mask, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.Raycast");

        /// <summary>
        /// Gives an object a NavMesh as its ground, for agents and <see cref="FindPath(Vector3, Vector3, List{Vector3})"/> to walk
        /// beside those baked in the editor: <c>Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor))</c>. The mesh is in
        /// the object's own space, so the ground moves with the object, and it's gone when the object is. An empty NavMesh takes it
        /// away. It's walked from the next tick on.
        /// </summary>
        /// <param name="radius">
        /// How wide those who walk it are, from their middle. What's cut in the ground leaves that much room around it, as a baked
        /// NavMesh does around its walls.
        /// </param>
        /// <param name="step">How high they step up. A link joins ground that's as far above or below its ends as that.</param>
        public static void SetGround(Shown on, NavMesh mesh, float radius = 0.5f, float step = 0.4f) => throw PlainCSharp.Simulated("Navigation.SetGround");
        /// <summary>Gives an entity a NavMesh as its ground, as the one for an object does.</summary>
        public static void SetGround(Entity on, NavMesh mesh, float radius = 0.5f, float step = 0.4f) => throw PlainCSharp.Simulated("Navigation.SetGround");

#if !GODOT
        /// <summary>
        /// Gives an object an obstacle that the match's agents go around, or changes the one it has:
        /// <c>Navigation.SetObstacle(this, new Navigation.Obstacle { size = new Vector3(2, 2, 1), carving = true })</c>. It's what a
        /// NavMesh Obstacle on the object is, for one that code makes. It's gone when the object is.
        /// </summary>
        public static void SetObstacle(Shown on, Obstacle obstacle) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>Gives an entity an obstacle that the match's agents go around, or changes the one it has.</summary>
        public static void SetObstacle(Entity on, Obstacle obstacle) => throw PlainCSharp.Simulated("Navigation.SetObstacle");

        /// <summary>Takes an object's obstacle away, and the hole it cut.</summary>
        public static void RemoveObstacle(Shown on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");
        /// <summary>Takes an entity's obstacle away, and the hole it cut.</summary>
        public static void RemoveObstacle(Entity on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");

        /// <summary>
        /// What agents go around, with the members of Unity's NavMeshObstacle: a box of one meter that doesn't carve, where
        /// nothing else is said. Given to an object with <see cref="SetObstacle(SimulatedIdentity, Obstacle)"/>.
        /// </summary>
        public struct Obstacle
        {
            // Each is kept as how it differs from what one starts as: a struct that's all zeros is one just made
            bool off, round, moving, sized, moves, waits;
            Vector3 extents;
            float threshold, time;

            Vector3 Extents { get => sized ? extents : new Vector3(0.5f, 0.5f, 0.5f); set { extents = value; sized = true; } }

            /// <summary>Whether it's there: agents walk through one that's off, and its hole is gone.</summary>
            public bool enabled { get => !off; set => off = !value; }
            /// <summary>A box, or a capsule, which stands upright.</summary>
            public UnityEngine.AI.NavMeshObstacleShape shape
            {
                get => round ? UnityEngine.AI.NavMeshObstacleShape.Capsule : UnityEngine.AI.NavMeshObstacleShape.Box;
                set => round = value != UnityEngine.AI.NavMeshObstacleShape.Box;
            }
            /// <summary>Its middle, in the object's own space.</summary>
            public Vector3 center { get; set; }
            /// <summary>How big it is, in the object's own space. A capsule's radius and height are the same size said otherwise.</summary>
            public Vector3 size { get => Extents * 2; set => Extents = value * 0.5f; }
            /// <summary>How wide it is, from its middle.</summary>
            public float radius { get => Extents.x; set => Extents = new Vector3(value, Extents.y, value); }
            /// <summary>How high it is.</summary>
            public float height { get => Extents.y * 2; set => Extents = new Vector3(Extents.x, value * 0.5f, Extents.z); }
            /// <summary>Whether it cuts a hole in the NavMesh, so that paths lead around it, or nowhere where it shuts the only way.</summary>
            public bool carving { get; set; }
            /// <summary>Whether it only carves while it stands still. Off, its hole moves along with it.</summary>
            public bool carveOnlyStationary { get => !moving; set => moving = !value; }
            /// <summary>How far it moves, in meters, before it counts as moving.</summary>
            public float carvingMoveThreshold { get => moves ? threshold : 0.1f; set { threshold = value; moves = true; } }
            /// <summary>How long it stands still, in seconds, before it carves again.</summary>
            public float carvingTimeToStationary { get => waits ? time : 0.5f; set { time = value; waits = true; } }
        }

        /// <summary>
        /// Gives an object links that the match's agents go over, all of them at once: <c>Navigation.SetLinks(this, links)</c>, with a
        /// list of <see cref="Link"/>. They take the place of those it was given before, and an empty list takes them away. A NavMesh
        /// Link on the object stays as it is.
        /// </summary>
        public static void SetLinks(Shown on, List<Link> links) => throw PlainCSharp.Simulated("Navigation.SetLinks");
        /// <summary>Gives an entity links that the match's agents go over, in place of those it was given before.</summary>
        public static void SetLinks(Entity on, List<Link> links) => throw PlainCSharp.Simulated("Navigation.SetLinks");

        /// <summary>
        /// A way from one point of the ground to another that agents go over, with the members and the defaults of Unity's
        /// NavMeshLink. Given to an object with <see cref="SetLinks(SimulatedIdentity, List{Link})"/>.
        /// </summary>
        public struct Link
        {
            // Each is kept as how it differs from what one starts as: a struct that's all zeros is one just made
            bool off, shut, oneWay, starts, ends, costs;
            Vector3 start, end;
            float cost;
            string agent;

            /// <summary>Whether it's there.</summary>
            public bool enabled { get => !off; set => off = !value; }
            /// <summary>Whether agents may go into it. One that's on it already goes on.</summary>
            public bool activated { get => !shut; set => shut = !value; }
            /// <summary>Where it starts, in the object's own space.</summary>
            public Vector3 startPoint { get => starts ? start : new Vector3(0, 0, -2.5f); set { start = value; starts = true; } }
            /// <summary>Where it ends, in the object's own space.</summary>
            public Vector3 endPoint { get => ends ? end : new Vector3(0, 0, 2.5f); set { end = value; ends = true; } }
            /// <summary>The object it starts at, instead of <see cref="startPoint"/>.</summary>
            public Transform startTransform { get; set; }
            /// <summary>The object it ends at, instead of <see cref="endPoint"/>.</summary>
            public Transform endTransform { get; set; }
            /// <summary>How wide it is, across the way it goes. 0 is a point.</summary>
            public float width { get; set; }
            /// <summary>What a meter of it costs, instead of what its <see cref="area"/> does. Below 0, it's the area's.</summary>
            public float costModifier { get => costs ? cost : -1; set { cost = value; costs = true; } }
            /// <summary>Whether it goes both ways. Off, only from its start to its end.</summary>
            public bool bidirectional { get => !oneWay; set => oneWay = !value; }
            /// <summary>Whether it moves along with its object. Off, it stays where it was given.</summary>
            public bool autoUpdate { get; set; }
            /// <summary>Its area, by the number the Navigation window has it under. Who doesn't walk that area doesn't take the link.</summary>
            public int area { get; set; }
            /// <summary>Whose it is, by the agent type's name in the Navigation window. Empty is the window's first, Humanoid.</summary>
            public string agentType { get => agent ?? ""; set => agent = value; }

            [System.Obsolete("Use agentType, the agent type's name in the Navigation window.", true), System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
            public int agentTypeID { get => throw PlainCSharp.Simulated("Navigation.Link.agentTypeID"); set => throw PlainCSharp.Simulated("Navigation.Link.agentTypeID"); }
        }

        /// <summary>
        /// A link that an agent is on, or comes to next (<see cref="PurrNavMeshAgent.currentOffMeshLinkData"/>), with the members of
        /// Unity's OffMeshLinkData, for the match's agents.
        /// </summary>
        public struct OffMeshLinkData
        {
            /// <summary>Whether there is one. Nothing else of it means anything where there isn't.</summary>
            public bool valid { get; internal set; }
            /// <summary>Whether agents may go into it.</summary>
            public bool activated => valid && IdentityHost.Current != null && IdentityHost.Current.LinkOpen(this);
            /// <summary>A NavMesh Link, or one the bake made: a drop or a jump.</summary>
            public UnityEngine.AI.OffMeshLinkType linkType { get; internal set; }
            /// <summary>The end of it that the agent goes in at.</summary>
            public Vector3 startPos { get; internal set; }
            /// <summary>The end of it that the agent comes out at.</summary>
            public Vector3 endPos { get; internal set; }

            // Which one it is, as the match says it (packages/navigation/link.purr: LinkCrossing)
            internal Entity link;
            internal int index, surface;

#if PURR_AI_NAVIGATION
            /// <summary>The NavMesh Link it is. None for one that the bake made, or that code did.</summary>
            public global::Unity.AI.Navigation.NavMeshLink owner { get; internal set; }
#elif PURR_UNITY_AI
#pragma warning disable 618 // Unity's older component, which is the only one a project without its AI Navigation package has
            /// <summary>The Off Mesh Link it is. None for one that the bake made, or that code did.</summary>
            public UnityEngine.AI.OffMeshLink owner { get; internal set; }
#pragma warning restore 618
#endif
#if PURR_UNITY_AI
            [System.Obsolete("Use `owner`. In simulated code, that's the link whichever of Unity's two components it is.", true), System.ComponentModel.EditorBrowsable(System.ComponentModel.EditorBrowsableState.Never)]
            public Object offMeshLink => throw PlainCSharp.Simulated("Navigation.OffMeshLinkData.offMeshLink");

            [System.Obsolete("Unity's OffMeshLinkData is for its own NavMeshAgent. A PurrNavMeshAgent gives you a `Navigation.OffMeshLinkData`, which has the same members: write that, or `var`.", true)]
            public static implicit operator UnityEngine.AI.OffMeshLinkData(OffMeshLinkData ours) => throw PlainCSharp.Simulated("Navigation.OffMeshLinkData.op_Implicit");
#endif
        }
#endif

#if GODOT
        /// <summary>
        /// Puts an obstacle where a node is, by the settings of a <see cref="NavigationObstacle3D"/>:
        /// <c>Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f })</c>. Agents go around it, and with
        /// <see cref="Obstacle.AffectNavigationMesh"/> it cuts a hole in the ground. It goes where the node goes, and is gone when
        /// the node is. Set again, it's another.
        /// </summary>
        public static void SetObstacle(Shown on, Obstacle shape) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>Gives an entity an obstacle that the match's agents go around.</summary>
        public static void SetObstacle(Entity on, Obstacle shape) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>Takes away the obstacle that <see cref="SetObstacle(Shown, Obstacle)"/> gave a node.</summary>
        public static void RemoveObstacle(Shown on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");
        /// <summary>Takes an entity's obstacle away, and the hole it cut.</summary>
        public static void RemoveObstacle(Entity on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");

        /// <summary>What <see cref="SetObstacle(Shown, Obstacle)"/> gives a node: a <see cref="NavigationObstacle3D"/>'s settings, by their names and with its defaults.</summary>
        public struct Obstacle
        {
            /// <summary>How wide it is, from its middle. 0 is no circle.</summary>
            public float Radius;
            /// <summary>Its corners, for one that isn't round. The order they go round in says whether agents are kept out of it or in: turn it round for the other.</summary>
            public Vector3[] Vertices;
            /// <summary>How it goes, for those who avoid it. Left at 0, it's measured.</summary>
            public Vector3 Velocity;
            /// <summary>Whether agents avoid it in all three directions, by <see cref="Radius"/> alone.</summary>
            public bool Use3DAvoidance;
            /// <summary>Whether it cuts a hole in the ground, which paths lead around.</summary>
            public bool AffectNavigationMesh;
            /// <summary>Whether that hole is as wide as the obstacle, and not wider by the radius of those who walk the ground.</summary>
            public bool CarveNavigationMesh;

            // (null is the default, so one that nothing was set of has them too)
            float? height;
            bool? avoided;
            uint? layers;

            /// <summary>How tall it is.</summary>
            public float Height { get => height ?? 1f; set => height = value; }
            /// <summary>Whether agents avoid it.</summary>
            public bool AvoidanceEnabled { get => avoided ?? true; set => avoided = value; }
            /// <summary>The avoidance layers it's on: agents whose <c>AvoidanceMask</c> has one of them avoid it.</summary>
            public uint AvoidanceLayers { get => layers ?? 1; set => layers = value; }
        }

        /// <summary>
        /// Gives a node ways from one place on the ground to another, such as jumps, ladders and teleporters:
        /// <c>Navigation.SetLinks(this, new List&lt;Navigation.Link&gt; { new Navigation.Link { EndPosition = new Vector3(0, 0, -4) } })</c>. Paths and
        /// agents go over them as over a <see cref="NavigationLink3D"/> in the scene. They're in place of those it was given before,
        /// move with the node and go with it. An empty list takes them away.
        /// </summary>
        public static void SetLinks(Shown on, List<Link> links) => throw PlainCSharp.Simulated("Navigation.SetLinks");
        /// <summary>Gives an entity links that the match's agents go over, in place of those it was given before.</summary>
        public static void SetLinks(Entity on, List<Link> links) => throw PlainCSharp.Simulated("Navigation.SetLinks");

        /// <summary>One of those <see cref="SetLinks(Shown, List{Link})"/> gives a node: a <see cref="NavigationLink3D"/>'s settings, by their names and with its defaults.</summary>
        public struct Link
        {
            /// <summary>Where it begins, from the node's own place, which it turns with. It joins the nearest ground within the project's Default Link Connection Radius.</summary>
            public Vector3 StartPosition;
            /// <summary>Where it leads, from the node's own place.</summary>
            public Vector3 EndPosition;
            /// <summary>What going into it costs a path, in meters of walking.</summary>
            public float EnterCost;

            // (null is the default, so one that nothing was set of has them too)
            bool? there, both;
            uint? layers;
            float? cost;

            /// <summary>Whether paths may lead over it.</summary>
            public bool Enabled { get => there ?? true; set => there = value; }
            /// <summary>Whether it's gone over from its end to its start too.</summary>
            public bool Bidirectional { get => both ?? true; set => both = value; }
            /// <summary>Who may go over it: agents that have one of these navigation layers.</summary>
            public uint NavigationLayers { get => layers ?? 1; set => layers = value; }
            /// <summary>What each meter of it costs, against 1 for one of plain ground.</summary>
            public float TravelCost { get => cost ?? 1f; set => cost = value; }
        }
#endif

#if !GODOT
        /// <summary>
        /// The NavMeshes baked for another agent type, by its name in the Navigation window: <c>Navigation.For("Large")</c>.
        /// Without it, they are those of the window's first, Humanoid.
        /// </summary>
        public static AgentType For(string agentType) => throw PlainCSharp.Simulated("Navigation.For");

        /// <summary>The NavMeshes baked for one agent type (<see cref="Navigation.For"/>).</summary>
        public struct AgentType
        {
            /// <inheritdoc cref="Navigation.FindPath(Vector3, Vector3, List{Vector3})"/>
            public PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.AgentType.FindPath");
            /// <inheritdoc cref="Navigation.FindPath(Vector3, Vector3, int, List{Vector3})"/>
            public PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.AgentType.FindPath");
            /// <inheritdoc cref="Navigation.Nearest(Vector3, out Vector3)"/>
            public bool Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.AgentType.Nearest");
            /// <inheritdoc cref="Navigation.Nearest(Vector3, int, out Vector3)"/>
            public bool Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.AgentType.Nearest");
            /// <inheritdoc cref="Navigation.Raycast(Vector3, Vector3, out Vector3)"/>
            public bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.AgentType.Raycast");
            /// <inheritdoc cref="Navigation.Raycast(Vector3, Vector3, int, out Vector3)"/>
            public bool Raycast(Vector3 from, Vector3 to, int mask, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.AgentType.Raycast");
        }
#endif

        /// <summary>
        /// Ground made in code for AI to walk on, usually with <c>FromMesh</c>. Its triangles face up.
        /// </summary>
        public struct NavMesh
        {
#if GODOT
            /// <summary>The points of the ground.</summary>
            public List<Vector3> Vertices;

            /// <summary>The triangles, as three indices into <c>Vertices</c> each.</summary>
            public List<int> Indices;

            /// <summary>Each triangle's area, from 0 to 31. Empty means they are all 0.</summary>
            public List<int> Areas;

            /// <summary>
            /// What a meter costs in each area, 1 or more. Paths avoid areas that cost more. Empty means they all cost
            /// 1.
            /// </summary>
            public List<float> Costs;

            /// <summary>Whether <c>Build</c> has run, so paths can be found.</summary>
            public bool Built;

            /// <summary>How many triangles the ground has.</summary>
            public int TriangleCount() => (Indices?.Count ?? 0) / 3;
#else
            /// <summary>The points of the ground.</summary>
            public List<Vector3> vertices;

            /// <summary>The triangles, as three indices into <c>vertices</c> each.</summary>
            public List<int> indices;

            /// <summary>Each triangle's area, from 0 to 31. Empty means they are all 0.</summary>
            public List<int> areas;

            /// <summary>
            /// What a meter costs in each area, 1 or more. Paths avoid areas that cost more. Empty means they all cost
            /// 1.
            /// </summary>
            public List<float> costs;

            /// <summary>Whether <c>Build</c> has run, so paths can be found.</summary>
            public bool built;

            /// <summary>How many triangles the ground has.</summary>
            public int TriangleCount() => (indices?.Count ?? 0) / 3;
#endif

            /// <summary>
            /// Gets the ground ready for paths. Call it after you change its lists. False if they don't fit together,
            /// like an index with no vertex.
            /// </summary>
            public bool Build() => throw PlainCSharp.Simulated("Navigation.NavMesh.Build");

            /// <summary>
            /// The walkable point nearest <paramref name="p"/>, in the areas in <paramref name="mask"/> alone. Returns
            /// its triangle, or -1 if there is none.
            /// </summary>
            public int Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.NavMesh.Nearest");

            /// <summary>
            /// The walkable point nearest <paramref name="p"/>. Returns its triangle, or -1 if there is none.
            /// </summary>
            public int Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.NavMesh.Nearest");

            /// <summary>
            /// The cheapest path, through the areas in <paramref name="mask"/> alone. <paramref name="corners"/> gets
            /// the points to walk to in turn, with both ends.
            /// </summary>
            public PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.NavMesh.FindPath");

            /// <summary>
            /// The cheapest path. <paramref name="corners"/> gets the points to walk to in turn, with both ends.
            /// </summary>
            public PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.NavMesh.FindPath");

            /// <summary>
            /// Whether something stops a straight walk along the ground, in the areas in <paramref name="mask"/> alone,
            /// and where.
            /// </summary>
            public bool Raycast(Vector3 from, Vector3 to, int mask, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.NavMesh.Raycast");

            /// <summary>Whether something stops a straight walk along the ground, and where.</summary>
            public bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.NavMesh.Raycast");

            /// <summary>Makes ground from a mesh, ready for paths.</summary>
            public static NavMesh FromMesh(Geometry.Mesh mesh) => throw PlainCSharp.Simulated("Navigation.NavMesh.FromMesh");
        }
    }
}

#if !GODOT && !PURR_UNITY_AI
namespace UnityEngine.AI
{
    // Unity's own is in its AI module: code that names Navigation.Obstacle's shape is the same in a project without it
    /// <summary>The shape of an obstacle.</summary>
    public enum NavMeshObstacleShape { Capsule = 0, Box = 1 }

    /// <summary>What kind of link an agent is on.</summary>
    public enum OffMeshLinkType { LinkTypeManual = 0, LinkTypeDropDown = 1, LinkTypeJumpAcross = 2 }
}
#endif
