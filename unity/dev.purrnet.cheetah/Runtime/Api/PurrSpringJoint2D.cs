// Unity's SpringJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Keeps two bodies a distance apart with a spring.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Spring Joint 2D")]
    public sealed class PurrSpringJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.DistanceJoint";
        private protected override int Sprung => 1;
        [SerializeField] bool m_AutoConfigureDistance = true;
        [SerializeField] float m_Distance = 1f;
        [SerializeField] float m_DampingRatio;
        [SerializeField] float m_Frequency = 1f;

        /// <summary>Whether <c>distance</c> follows from where the two bodies start. Set it in the Inspector.</summary>
        public bool autoConfigureDistance { get => m_AutoConfigureDistance; set => Set(ref m_AutoConfigureDistance, value, "autoConfigureDistance"); }

        /// <summary>How far apart the spring keeps the bodies.</summary>
        public float distance { get => m_Distance; set => Set(ref m_Distance, value, "distance"); }

        /// <summary>How quickly the spring stops bouncing. 0 bounces longest, and 1 not at all.</summary>
        public float dampingRatio { get => m_DampingRatio; set => Set(ref m_DampingRatio, value, "dampingRatio"); }

        /// <summary>How stiff the spring is, in bounces per second. 0 doesn't give at all.</summary>
        public float frequency { get => m_Frequency; set => Set(ref m_Frequency, value, "frequency"); }
    }
}
#endif
