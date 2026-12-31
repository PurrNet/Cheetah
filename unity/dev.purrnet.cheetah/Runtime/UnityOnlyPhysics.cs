using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Keeps this GameObject's colliders, and those of every object under it, Unity's own physics: purr unity leaves
    // them out of the simulation, and the runner leaves them as they are. Without it
    // every collider in a prefab or scene the game has is a shape of the match's, scenery where no PurrRigidbody is on
    // it or above it. A Rigidbody of Unity's own keeps its object and all under it Unity's the same way, so this is
    // for what has none: a trigger volume only this machine's scripts hear, a collider the match must not land on.
    //
    // purr finds it by its script's GUID (this file's .meta: PURR_UNITY_ONLY_PHYSICS_GUID in compiler/cli/unity_assets.h).
    /// <summary>
    /// Keeps this object's colliders, and those under it, in Unity's own physics, so nothing in the match touches them.
    /// For a trigger that only this machine's scripts hear, for example.
    /// </summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Unity Only Physics")]
    public sealed class UnityOnlyPhysics : MonoBehaviour
    {
    }
}
