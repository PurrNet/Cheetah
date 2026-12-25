// Unity's WheelJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and its
// members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    [AddComponentMenu("PurrNet Cheetah/Purr Wheel Joint 2D")]
    public sealed class PurrWheelJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.WheelJoint";
        [SerializeField] Suspension m_Suspension = new Suspension { m_DampingRatio = 0.7f, m_Frequency = 2f, m_Angle = 90f };
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor = new Motor { m_MaximumMotorForce = 10000f };

        public JointSuspension2D suspension { get => Of(m_Suspension); set => Set(ref m_Suspension, Of(value), "suspension"); }
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }

        // How the wheel is along its suspension and turns, as the match has it (zero where it hasn't the joint): its
        // angle the connected body's turn from the object's, in degrees
        public float jointTranslation => Held(out var j) ? TranslationOf(j) : 0f;
        public float jointLinearSpeed => Held(out var j) ? LinearSpeedOf(j) : 0f;
        public float jointSpeed => Held(out var j) ? SpinOf(j) : 0f;
        public float jointAngle => Held(out var j) ? Wrap(j.B.Angle - j.A.Angle) * Degrees : 0f;
        public float GetMotorTorque(float timeStep) => 0f;
    }
}
#endif
