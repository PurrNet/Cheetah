using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Says that simulated code never moves, resizes or switches the colliders of this GameObject and of every object under
    // it that are scenery (no PurrRigidbody or CharacterController on them or above them): a level's walls and floors.
    // Without it the match looks at every collider in every tick for a change; with it, once. Destroying one, turning its
    // GameObject off and on and unloading its scene work as ever. Under it, a collider that a script on its own object or
    // one above it changes is left as it was, and the build says so.
    //
    // purr finds it by its script's GUID (this file's .meta: PURR_IMMUTABLE_COLLIDERS_GUID in compiler/cli/unity_assets.h)
    // and gives each such collider's entity the Box3D package's Immutable.
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Immutable Colliders")]
    public sealed class ImmutableColliders : MonoBehaviour
    {
    }
}
