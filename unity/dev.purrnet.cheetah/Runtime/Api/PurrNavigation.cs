// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Deterministic navigation mesh (`Navigation.NavMesh`, `Navigation.PathStatus`) in simulated code:
// lowers to packages/navigation (`Navigation.NavMesh`, `Navigation.PathStatus`).

using System.Collections.Generic;
#if GODOT
using Godot;
#else
using UnityEngine;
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
