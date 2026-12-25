// Unity's SpringJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and its
// members (PurrJoint.cs).

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
    [AddComponentMenu("PurrNet Cheetah/Purr Spring Joint")]
    public sealed class PurrSpringJoint : PurrJoint
    {
        private protected override string Settings => "Box3D.DistanceJoint";
        [SerializeField] float m_Spring = 10f;
        [SerializeField] float m_Damper = 0.2f;
        [SerializeField] float m_MinDistance;
        [SerializeField] float m_MaxDistance;
        [SerializeField] float m_Tolerance = 0.025f;

        public float spring { get => m_Spring; set => Set(ref m_Spring, value, "spring"); }
        public float damper { get => m_Damper; set => Set(ref m_Damper, value, "damper"); }
        public float minDistance { get => m_MinDistance; set => Set(ref m_MinDistance, value, "minDistance"); }
        public float maxDistance { get => m_MaxDistance; set => Set(ref m_MaxDistance, value, "maxDistance"); }
        public float tolerance { get => m_Tolerance; set => Set(ref m_Tolerance, value, "tolerance"); }
    }
}
#endif
