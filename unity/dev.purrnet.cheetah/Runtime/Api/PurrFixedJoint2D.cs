// Unity's FixedJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and its
// members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Holds two bodies together as if they were one. With a <c>frequency</c>, they can turn against each other a
    /// little.
    /// </summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Fixed Joint 2D")]
    public sealed class PurrFixedJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.WeldJoint";
        [SerializeField] float m_DampingRatio;
        [SerializeField] float m_Frequency;

        /// <summary>How quickly its turning stops bouncing. 0 bounces longest, and 1 not at all.</summary>
        public float dampingRatio { get => m_DampingRatio; set => Set(ref m_DampingRatio, value, "dampingRatio"); }

        /// <summary>How stiff its turning is, in bounces per second. 0 doesn't give at all.</summary>
        public float frequency { get => m_Frequency; set => Set(ref m_Frequency, value, "frequency"); }

        // The angle between the two bodies as the joint was made, as the match has it (zero where it hasn't the joint)
        /// <summary>The angle between the two bodies that it keeps, in degrees.</summary>
        public float referenceAngle => Held(out var j) ? Wrap(j.AngleA - j.AngleB) * Degrees : 0f;
    }
}
#endif
