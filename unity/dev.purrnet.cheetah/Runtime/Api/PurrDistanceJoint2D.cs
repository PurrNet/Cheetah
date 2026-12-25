// Unity's DistanceJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    [AddComponentMenu("PurrNet Cheetah/Purr Distance Joint 2D")]
    public sealed class PurrDistanceJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.DistanceJoint";
        private protected override int Sprung => 0;
        [SerializeField] bool m_AutoConfigureDistance = true;
        [SerializeField] float m_Distance = 1f;
        [SerializeField] bool m_MaxDistanceOnly;

        public bool autoConfigureDistance { get => m_AutoConfigureDistance; set => Set(ref m_AutoConfigureDistance, value, "autoConfigureDistance"); }
        public float distance { get => m_Distance; set => Set(ref m_Distance, value, "distance"); }
        public bool maxDistanceOnly { get => m_MaxDistanceOnly; set => Set(ref m_MaxDistanceOnly, value, "maxDistanceOnly"); }
    }
}
#endif
