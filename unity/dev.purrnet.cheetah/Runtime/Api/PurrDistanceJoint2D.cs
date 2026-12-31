// Unity's DistanceJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Keeps two bodies a distance apart, like a rod or a rope.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Distance Joint 2D")]
    public sealed class PurrDistanceJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.DistanceJoint";
        private protected override int Sprung => 0;
        [SerializeField] bool m_AutoConfigureDistance = true;
        [SerializeField] float m_Distance = 1f;
        [SerializeField] bool m_MaxDistanceOnly;

        /// <summary>Whether <c>distance</c> follows from where the two bodies start. Set it in the Inspector.</summary>
        public bool autoConfigureDistance { get => m_AutoConfigureDistance; set => Set(ref m_AutoConfigureDistance, value, "autoConfigureDistance"); }

        /// <summary>How far apart the bodies are kept.</summary>
        public float distance { get => m_Distance; set => Set(ref m_Distance, value, "distance"); }

        /// <summary>Whether the bodies can also come closer, like on a rope.</summary>
        public bool maxDistanceOnly { get => m_MaxDistanceOnly; set => Set(ref m_MaxDistanceOnly, value, "maxDistanceOnly"); }
    }
}
#endif
