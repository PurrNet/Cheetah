// Unity's WheelJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and its
// members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Holds a wheel, the connected body, on this body's suspension. The wheel turns, and moves up and down.
    /// </summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Wheel Joint 2D")]
    public sealed class PurrWheelJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.WheelJoint";
        [SerializeField] Suspension m_Suspension = new Suspension { m_DampingRatio = 0.7f, m_Frequency = 2f, m_Angle = 90f };
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor = new Motor { m_MaximumMotorForce = 10000f };

        /// <summary>
        /// The suspension: how stiff it is, how quickly it stops bouncing, and the angle it moves along.
        /// </summary>
        public JointSuspension2D suspension { get => Of(m_Suspension); set => Set(ref m_Suspension, Of(value), "suspension"); }

        /// <summary>Whether the motor turns it.</summary>
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }

        /// <summary>
        /// The motor that turns it: the speed to reach, in degrees per second, and the most torque to do it with.
        /// </summary>
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }

        // How the wheel is along its suspension and turns, as the match has it (zero where it hasn't the joint): its
        // angle the connected body's turn from the object's, in degrees
        /// <summary>How far the suspension has moved.</summary>
        public float jointTranslation => Held(out var j) ? TranslationOf(j) : 0f;

        /// <summary>How fast the suspension moves, in units per second.</summary>
        public float jointLinearSpeed => Held(out var j) ? LinearSpeedOf(j) : 0f;

        /// <summary>How fast the wheel turns, in degrees per second.</summary>
        public float jointSpeed => Held(out var j) ? SpinOf(j) : 0f;

        /// <summary>How far the wheel has turned, in degrees.</summary>
        public float jointAngle => Held(out var j) ? Wrap(j.B.Angle - j.A.Angle) * Degrees : 0f;

        /// <summary>Not used here: always 0. Read <c>reactionTorque</c>.</summary>
        public float GetMotorTorque(float timeStep) => 0f;
    }
}
#endif
