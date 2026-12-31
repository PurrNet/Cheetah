// Unity's FixedJoint for an object whose body is a PurrRigidbody (PurrJoint.cs): the two bodies held as they are when
// the joint is made, so its anchors and axis say nothing and the Inspector leaves them out.

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Holds two bodies together as if they were one.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Fixed Joint")]
    public sealed class PurrFixedJoint : PurrJoint
    {
        private protected override string Settings => "Box3D.WeldJoint";
    }
}
#endif
