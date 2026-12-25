// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Procedural geometry in simulated code: lowers to packages/geometry (`Geometry.Mesh`, `Geometry.Bounds`).
// Deterministic on every machine so procedural meshes built from the match's seed match bit-for-bit.

using System.Collections.Generic;
#if GODOT
using Godot;
using Vector2Int = Godot.Vector2I;
#else
using UnityEngine;
#endif

namespace PurrNet.Cheetah
{
    public static class Geometry
    {
        public struct Bounds
        {
#if GODOT
            public Vector3 Min;
            public Vector3 Max;
            public bool Empty;

            public Vector3 Center() => Empty ? Vector3.Zero : (Min + Max) * 0.5f;
            public Vector3 Extents() => Empty ? Vector3.Zero : (Max - Min) * 0.5f;
#else
            public Vector3 min;
            public Vector3 max;
            public bool empty;

            public Vector3 Center() => empty ? Vector3.zero : (min + max) * 0.5f;
            public Vector3 Extents() => empty ? Vector3.zero : (max - min) * 0.5f;
#endif
        }

        public struct Mesh
        {
#if GODOT
            public List<Vector3> Vertices;
            public List<Vector3> Normals;
            public List<Vector4> Tangents;
            public List<Vector2> Uvs;
            public List<int> Indices;

            public int TriangleCount() => (Indices?.Count ?? 0) / 3;
            public void Clear()
            {
                Vertices?.Clear();
                Normals?.Clear();
                Tangents?.Clear();
                Uvs?.Clear();
                Indices?.Clear();
            }
#else
            public List<Vector3> vertices;
            public List<Vector3> normals;
            public List<Vector4> tangents;
            public List<Vector2> uvs;
            public List<int> indices;

            public int TriangleCount() => (indices?.Count ?? 0) / 3;
            public void Clear()
            {
                vertices?.Clear();
                normals?.Clear();
                tangents?.Clear();
                uvs?.Clear();
                indices?.Clear();
            }
#endif

            public Bounds GetBounds() => throw PlainCSharp.Simulated("Geometry.Mesh.GetBounds");
            public bool Valid() => throw PlainCSharp.Simulated("Geometry.Mesh.Valid");
            public bool AddBox(Vector3 center, Vector3 size) => throw PlainCSharp.Simulated("Geometry.Mesh.AddBox");
            public bool AddGrid(Vector3 center, Vector2 size, Vector2Int cells, List<float> heights = null) => throw PlainCSharp.Simulated("Geometry.Mesh.AddGrid");
            public bool AddSphere(Vector3 center, float radius, int segments, int rings) => throw PlainCSharp.Simulated("Geometry.Mesh.AddSphere");
            public bool AddCylinder(Vector3 center, float radius, float height, int segments) => throw PlainCSharp.Simulated("Geometry.Mesh.AddCylinder");
            public void Append(Mesh other) => throw PlainCSharp.Simulated("Geometry.Mesh.Append");
            public int Weld(float tolerance = 0f) => throw PlainCSharp.Simulated("Geometry.Mesh.Weld");
            public void RecalculateNormals() => throw PlainCSharp.Simulated("Geometry.Mesh.RecalculateNormals");
            public bool RecalculateTangents() => throw PlainCSharp.Simulated("Geometry.Mesh.RecalculateTangents");
            public void Transform(Vector3 offset, Quaternion rotation, Vector3 scale) => throw PlainCSharp.Simulated("Geometry.Mesh.Transform");
            public void FlipWinding() => throw PlainCSharp.Simulated("Geometry.Mesh.FlipWinding");
        }
    }
}
