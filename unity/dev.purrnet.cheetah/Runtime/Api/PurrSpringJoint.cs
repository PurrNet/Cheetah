// Unity's SpringJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and its
// members (PurrJoint.cs).

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Pulls two bodies together like a spring when they're too far apart.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Spring Joint")]
    public sealed class PurrSpringJoint : PurrJoint
    {
        private protected override string Settings => "Box3D.DistanceJoint";
        [SerializeField] float m_Spring = 10f;
        [SerializeField] float m_Damper = 0.2f;
        [SerializeField] float m_MinDistance;
        [SerializeField] float m_MaxDistance;
        [SerializeField] float m_Tolerance = 0.025f;

        /// <summary>How strong the spring is.</summary>
        public float spring { get => m_Spring; set => Set(ref m_Spring, value, "spring"); }

        /// <summary>How quickly the spring stops bouncing.</summary>
        public float damper { get => m_Damper; set => Set(ref m_Damper, value, "damper"); }

        /// <summary>Not used here: the spring never pushes the bodies apart.</summary>
        public float minDistance { get => m_MinDistance; set => Set(ref m_MinDistance, value, "minDistance"); }

        /// <summary>The spring pulls when the bodies are farther apart than this.</summary>
        public float maxDistance { get => m_MaxDistance; set => Set(ref m_MaxDistance, value, "maxDistance"); }

        /// <summary>How much farther than <c>maxDistance</c> they may be before it pulls.</summary>
        public float tolerance { get => m_Tolerance; set => Set(ref m_Tolerance, value, "tolerance"); }
    }
}
#endif
