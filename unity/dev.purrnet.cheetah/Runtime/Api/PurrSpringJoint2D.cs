// Unity's SpringJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    [AddComponentMenu("PurrNet Cheetah/Purr Spring Joint 2D")]
    public sealed class PurrSpringJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.DistanceJoint";
        private protected override int Sprung => 1;
        [SerializeField] bool m_AutoConfigureDistance = true;
        [SerializeField] float m_Distance = 1f;
        [SerializeField] float m_DampingRatio;
        [SerializeField] float m_Frequency = 1f;

        public bool autoConfigureDistance { get => m_AutoConfigureDistance; set => Set(ref m_AutoConfigureDistance, value, "autoConfigureDistance"); }
        public float distance { get => m_Distance; set => Set(ref m_Distance, value, "distance"); }
        public float dampingRatio { get => m_DampingRatio; set => Set(ref m_DampingRatio, value, "dampingRatio"); }
        public float frequency { get => m_Frequency; set => Set(ref m_Frequency, value, "frequency"); }
    }
}
#endif
