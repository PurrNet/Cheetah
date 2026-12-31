// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Runtime procedural triangle-mesh collider for simulated code: lowers to Box3D.MeshCollider.
// Add it to a GameObject or a node, or spawn it in simulated code, then call Set(mesh) or Set(vertices, indices).

using System.Collections.Generic;
#if GODOT
using Godot;
#else
using UnityEngine;
#endif

namespace PurrNet.Cheetah
{
#if GODOT
    /// <summary>A collider for a mesh made in simulated code, like ground built from the match's seed.</summary>
    [Icon("res://addons/purr/icons/PurrMeshCollider.svg")]
    public partial class PurrMeshCollider : Node3D, IComponent
#else
    /// <summary>A collider for a mesh made in simulated code, like ground built from the match's seed.</summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Mesh Collider")]
    public sealed class PurrMeshCollider : MonoBehaviour, IComponent
#endif
    {
        /// <summary>Collides as this mesh from now on. Simulated code only.</summary>
        public void Set(Geometry.Mesh mesh) => throw PlainCSharp.Simulated("PurrMeshCollider.Set");

        /// <summary>
        /// Collides as these triangles from now on: three indices into <c>vertices</c> each. Simulated code only.
        /// </summary>
        public void Set(List<Vector3> vertices, List<int> indices) => throw PlainCSharp.Simulated("PurrMeshCollider.Set");

        /// <summary>Removes the mesh, so nothing collides with it. Simulated code only.</summary>
        public void Clear() => throw PlainCSharp.Simulated("PurrMeshCollider.Clear");
    }
}
