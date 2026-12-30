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
    public static class Navigation
    {
        public enum PathStatus
        {
            Complete = 0,
            Partial = 1,
            Invalid = 2,
        }

#if GODOT
        /// <summary>
        /// The path from <paramref name="from"/> to <paramref name="to"/> over the navigation meshes baked in the match's
        /// scenes, as its corners: both ends are in it, each at the nearest walkable point. Every machine finds the same path.
        /// <see cref="PathStatus.Partial"/> leads as near as can be walked.
        /// </summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
        /// <summary>...through the regions with a navigation layer in <paramref name="mask"/> alone.</summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
#else
        /// <summary>
        /// The path from <paramref name="from"/> to <paramref name="to"/> over the NavMeshes baked in the match's scenes, as
        /// its corners: both ends are in it, each at the nearest walkable point. Every machine finds the same path.
        /// <see cref="PathStatus.Partial"/> leads as near as can be walked.
        /// </summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
        /// <summary>...through the areas in <paramref name="mask"/> alone: <c>1 &lt;&lt; 3</c> is the fourth of the Navigation window's.</summary>
        public static PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.FindPath");
#endif

        /// <summary>The walkable point nearest <paramref name="p"/>. False where the match has no baked ground to walk.</summary>
        public static bool Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.Nearest");
        public static bool Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.Nearest");

        /// <summary>
        /// Whether something stops a straight walk along the ground from <paramref name="from"/> to <paramref name="to"/>, and
        /// where: the edge of what's walkable. Where nothing does, <paramref name="hit"/> is the end.
        /// </summary>
        public static bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.Raycast");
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
        public static void SetGround(Shown on, NavMesh mesh, float radius = 0.5f) => throw PlainCSharp.Simulated("Navigation.SetGround");
        /// <summary>...an entity.</summary>
        public static void SetGround(Entity on, NavMesh mesh, float radius = 0.5f) => throw PlainCSharp.Simulated("Navigation.SetGround");

#if !GODOT
        /// <summary>
        /// Gives an object an obstacle that the match's agents go around, or changes the one it has:
        /// <c>Navigation.SetObstacle(this, new Navigation.Obstacle { size = new Vector3(2, 2, 1), carving = true })</c>. It's what a
        /// NavMesh Obstacle on the object is, for one that code makes. It's gone when the object is.
        /// </summary>
        public static void SetObstacle(Shown on, Obstacle obstacle) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>...an entity.</summary>
        public static void SetObstacle(Entity on, Obstacle obstacle) => throw PlainCSharp.Simulated("Navigation.SetObstacle");

        /// <summary>Takes an object's obstacle away, and the hole it cut.</summary>
        public static void RemoveObstacle(Shown on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");
        /// <summary>...an entity's.</summary>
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
#endif

#if GODOT
        /// <summary>
        /// Puts an obstacle where a node is, by the settings of a <see cref="NavigationObstacle3D"/>:
        /// <c>Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f })</c>. Agents go around it, and with
        /// <see cref="Obstacle.AffectNavigationMesh"/> it cuts a hole in the ground. It goes where the node goes, and is gone when
        /// the node is. Set again, it's another.
        /// </summary>
        public static void SetObstacle(Shown on, Obstacle shape) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>...an entity.</summary>
        public static void SetObstacle(Entity on, Obstacle shape) => throw PlainCSharp.Simulated("Navigation.SetObstacle");
        /// <summary>Takes away the obstacle that <see cref="SetObstacle(Shown, Obstacle)"/> gave a node.</summary>
        public static void RemoveObstacle(Shown on) => throw PlainCSharp.Simulated("Navigation.RemoveObstacle");
        /// <summary>...an entity.</summary>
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
            public PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.AgentType.FindPath");
            public PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.AgentType.FindPath");
            public bool Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.AgentType.Nearest");
            public bool Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.AgentType.Nearest");
            public bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.AgentType.Raycast");
            public bool Raycast(Vector3 from, Vector3 to, int mask, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.AgentType.Raycast");
        }
#endif

        public struct NavMesh
        {
#if GODOT
            public List<Vector3> Vertices;
            public List<int> Indices;
            public List<int> Areas;
            public List<float> Costs;
            public bool Built;

            public int TriangleCount() => (Indices?.Count ?? 0) / 3;
#else
            public List<Vector3> vertices;
            public List<int> indices;
            public List<int> areas;
            public List<float> costs;
            public bool built;

            public int TriangleCount() => (indices?.Count ?? 0) / 3;
#endif

            public bool Build() => throw PlainCSharp.Simulated("Navigation.NavMesh.Build");
            public int Nearest(Vector3 p, int mask, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.NavMesh.Nearest");
            public int Nearest(Vector3 p, out Vector3 point) => throw PlainCSharp.Simulated("Navigation.NavMesh.Nearest");
            public PathStatus FindPath(Vector3 from, Vector3 to, int mask, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.NavMesh.FindPath");
            public PathStatus FindPath(Vector3 from, Vector3 to, List<Vector3> corners) => throw PlainCSharp.Simulated("Navigation.NavMesh.FindPath");
            public bool Raycast(Vector3 from, Vector3 to, int mask, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.NavMesh.Raycast");
            public bool Raycast(Vector3 from, Vector3 to, out Vector3 hit) => throw PlainCSharp.Simulated("Navigation.NavMesh.Raycast");
            public static NavMesh FromMesh(Geometry.Mesh mesh) => throw PlainCSharp.Simulated("Navigation.NavMesh.FromMesh");
        }
    }
}

#if !GODOT && !PURR_UNITY_AI
namespace UnityEngine.AI
{
    // Unity's own is in its AI module: code that names Navigation.Obstacle's shape is the same in a project without it
    public enum NavMeshObstacleShape { Capsule = 0, Box = 1 }
}
#endif
