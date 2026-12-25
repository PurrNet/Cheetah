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
    [Icon("res://addons/purr/icons/PurrMeshCollider.svg")]
    public partial class PurrMeshCollider : Node3D, IComponent
#else
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Mesh Collider")]
    public sealed class PurrMeshCollider : MonoBehaviour, IComponent
#endif
    {
        public void Set(Geometry.Mesh mesh) => throw PlainCSharp.Simulated("PurrMeshCollider.Set");
        public void Set(List<Vector3> vertices, List<int> indices) => throw PlainCSharp.Simulated("PurrMeshCollider.Set");
        public void Clear() => throw PlainCSharp.Simulated("PurrMeshCollider.Clear");
    }
}
