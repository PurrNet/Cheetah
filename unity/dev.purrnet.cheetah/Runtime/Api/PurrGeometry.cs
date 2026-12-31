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
    /// <summary>Builds meshes in simulated code, the same on every machine.</summary>
    public static class Geometry
    {
        /// <summary>The smallest box around a mesh, with sides along the axes.</summary>
        public struct Bounds
        {
#if GODOT
            /// <summary>Its lowest corner.</summary>
            public Vector3 Min;

            /// <summary>Its highest corner.</summary>
            public Vector3 Max;

            /// <summary>Whether there was nothing to put a box around.</summary>
            public bool Empty;

            /// <summary>The middle of the box, or zero if it's empty.</summary>
            public Vector3 Center() => Empty ? Vector3.Zero : (Min + Max) * 0.5f;

            /// <summary>Half of the box's size, or zero if it's empty.</summary>
            public Vector3 Extents() => Empty ? Vector3.Zero : (Max - Min) * 0.5f;
#else
            /// <summary>Its lowest corner.</summary>
            public Vector3 min;

            /// <summary>Its highest corner.</summary>
            public Vector3 max;

            /// <summary>Whether there was nothing to put a box around.</summary>
            public bool empty;

            /// <summary>The middle of the box, or zero if it's empty.</summary>
            public Vector3 Center() => empty ? Vector3.zero : (min + max) * 0.5f;

            /// <summary>Half of the box's size, or zero if it's empty.</summary>
            public Vector3 Extents() => empty ? Vector3.zero : (max - min) * 0.5f;
#endif
        }

        /// <summary>
        /// A mesh made in code: add shapes to it, then give it to a <c>PurrMeshCollider</c>, or to
        /// <c>Navigation.NavMesh.FromMesh</c> for AI to walk on.
        /// </summary>
        public struct Mesh
        {
#if GODOT
            /// <summary>The points of the mesh.</summary>
            public List<Vector3> Vertices;

            /// <summary>The way each vertex faces: one for each vertex, or empty.</summary>
            public List<Vector3> Normals;

            /// <summary>
            /// What a normal map needs at each vertex: one for each vertex, or empty. <c>RecalculateTangents</c> fills
            /// it.
            /// </summary>
            public List<Vector4> Tangents;

            /// <summary>Where each vertex is in the texture: one for each vertex, or empty.</summary>
            public List<Vector2> Uvs;

            /// <summary>The triangles, as three indices into <c>Vertices</c> each.</summary>
            public List<int> Indices;

            /// <summary>How many triangles the mesh has.</summary>
            public int TriangleCount() => (Indices?.Count ?? 0) / 3;

            /// <summary>Removes everything from the mesh.</summary>
            public void Clear()
            {
                Vertices?.Clear();
                Normals?.Clear();
                Tangents?.Clear();
                Uvs?.Clear();
                Indices?.Clear();
            }
#else
            /// <summary>The points of the mesh.</summary>
            public List<Vector3> vertices;

            /// <summary>The way each vertex faces: one for each vertex, or empty.</summary>
            public List<Vector3> normals;

            /// <summary>
            /// What a normal map needs at each vertex: one for each vertex, or empty. <c>RecalculateTangents</c> fills
            /// it.
            /// </summary>
            public List<Vector4> tangents;

            /// <summary>Where each vertex is in the texture: one for each vertex, or empty.</summary>
            public List<Vector2> uvs;

            /// <summary>The triangles, as three indices into <c>vertices</c> each.</summary>
            public List<int> indices;

            /// <summary>How many triangles the mesh has.</summary>
            public int TriangleCount() => (indices?.Count ?? 0) / 3;

            /// <summary>Removes everything from the mesh.</summary>
            public void Clear()
            {
                vertices?.Clear();
                normals?.Clear();
                tangents?.Clear();
                uvs?.Clear();
                indices?.Clear();
            }
#endif

            /// <summary>The smallest box around every vertex.</summary>
            public Bounds GetBounds() => throw PlainCSharp.Simulated("Geometry.Mesh.GetBounds");

            /// <summary>
            /// Whether the mesh is whole: every index is a vertex's, every point is a real number, and each list has
            /// one value for each vertex or is empty.
            /// </summary>
            public bool Valid() => throw PlainCSharp.Simulated("Geometry.Mesh.Valid");

            /// <summary>
            /// Adds a box around <c>center</c>, with hard edges. False, and nothing is added, if a size is below 0.
            /// </summary>
            public bool AddBox(Vector3 center, Vector3 size) => throw PlainCSharp.Simulated("Geometry.Mesh.AddBox");

            /// <summary>
            /// Adds flat ground around <c>center</c>, <c>cells</c> squares each way. <c>heights</c> raises its points,
            /// one for each corner: row by row along x, then the next z. False, and nothing is added, if there is less
            /// than 1 or more than 1,024 squares a side, or the wrong number of heights.
            /// </summary>
            public bool AddGrid(Vector3 center, Vector2 size, Vector2Int cells, List<float> heights = null) => throw PlainCSharp.Simulated("Geometry.Mesh.AddGrid");

            /// <summary>
            /// Adds a sphere, with <c>segments</c> around it (3 or more) and <c>rings</c> from top to bottom (2 or
            /// more). False, and nothing is added, if a number is out of range.
            /// </summary>
            public bool AddSphere(Vector3 center, float radius, int segments, int rings) => throw PlainCSharp.Simulated("Geometry.Mesh.AddSphere");

            /// <summary>
            /// Adds an upright cylinder with both ends closed, with <c>segments</c> around it, from 3 to 1,024. False,
            /// and nothing is added, if a number is out of range.
            /// </summary>
            public bool AddCylinder(Vector3 center, float radius, float height, int segments) => throw PlainCSharp.Simulated("Geometry.Mesh.AddCylinder");

            /// <summary>Adds another mesh's vertices and triangles to this one.</summary>
            public void Append(Mesh other) => throw PlainCSharp.Simulated("Geometry.Mesh.Append");

            /// <summary>
            /// Makes vertices that are closer than <c>tolerance</c> into one, if their normals and UVs are the same
            /// too. Returns how many it removed.
            /// </summary>
            public int Weld(float tolerance = 0f) => throw PlainCSharp.Simulated("Geometry.Mesh.Weld");

            /// <summary>
            /// Works out each vertex's normal from its triangles. Vertices that weren't welded keep a hard edge.
            /// </summary>
            public void RecalculateNormals() => throw PlainCSharp.Simulated("Geometry.Mesh.RecalculateNormals");

            /// <summary>
            /// Works out each vertex's tangent from its UV and normal. False, and nothing changes, if either is
            /// missing.
            /// </summary>
            public bool RecalculateTangents() => throw PlainCSharp.Simulated("Geometry.Mesh.RecalculateTangents");

            /// <summary>Scales every vertex, then turns it, then moves it.</summary>
            public void Transform(Vector3 offset, Quaternion rotation, Vector3 scale) => throw PlainCSharp.Simulated("Geometry.Mesh.Transform");

            /// <summary>Turns every triangle and normal over, so the front becomes the back.</summary>
            public void FlipWinding() => throw PlainCSharp.Simulated("Geometry.Mesh.FlipWinding");
        }
    }
}
