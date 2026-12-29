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
        public static void SetGround(Shown on, NavMesh mesh) => throw PlainCSharp.Simulated("Navigation.SetGround");
        /// <summary>...an entity.</summary>
        public static void SetGround(Entity on, NavMesh mesh) => throw PlainCSharp.Simulated("Navigation.SetGround");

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
