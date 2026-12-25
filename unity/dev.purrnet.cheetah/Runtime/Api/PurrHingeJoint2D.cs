// Unity's HingeJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and its
// members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    [AddComponentMenu("PurrNet Cheetah/Purr Hinge Joint 2D")]
    public sealed class PurrHingeJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.RevoluteJoint";
        [SerializeField] bool m_UseConnectedAnchor = true;
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor = new Motor { m_MaximumMotorForce = 10000f };
        [SerializeField] bool m_UseLimits;
        [SerializeField] AngleLimits m_AngleLimits = new AngleLimits { m_UpperAngle = 359f };

        public bool useConnectedAnchor { get => m_UseConnectedAnchor; set => Set(ref m_UseConnectedAnchor, value, "useConnectedAnchor"); }
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }
        public bool useLimits { get => m_UseLimits; set => Set(ref m_UseLimits, value, "useLimits"); }
        public JointAngleLimits2D limits { get => Of(m_AngleLimits); set => Set(ref m_AngleLimits, Of(value), "limits"); }

        // How the hinge is turned and turns, as the match has it (zero where it hasn't the joint), in degrees
        public JointLimitState2D limitState => JointLimitState2D.Inactive;
        public float referenceAngle => Held(out var j) ? Wrap(j.AngleA - j.AngleB) * Degrees : 0f;
        public float jointAngle => Held(out var j) ? AngleOf(j) : 0f;
        public float jointSpeed => Held(out var j) ? SpinOf(j) : 0f;
        public float GetMotorTorque(float timeStep) => 0f;
    }
}
#endif
