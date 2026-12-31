// Unity's FrictionJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Slows two bodies down against each other until they move together.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Friction Joint 2D")]
    public sealed class PurrFrictionJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.MotorJoint";
        [SerializeField] float m_MaxForce = 1f;
        [SerializeField] float m_MaxTorque = 1f;

        /// <summary>The most force it slows their moving with.</summary>
        public float maxForce { get => m_MaxForce; set => Set(ref m_MaxForce, value, "maxForce"); }

        /// <summary>The most torque it slows their turning with.</summary>
        public float maxTorque { get => m_MaxTorque; set => Set(ref m_MaxTorque, value, "maxTorque"); }
    }
}
#endif
