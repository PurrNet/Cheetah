// Unity's HingeJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and its
// members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Lets a body turn around a point, like a door or a wheel.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Hinge Joint 2D")]
    public sealed class PurrHingeJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.RevoluteJoint";
        [SerializeField] bool m_UseConnectedAnchor = true;
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor = new Motor { m_MaximumMotorForce = 10000f };
        [SerializeField] bool m_UseLimits;
        [SerializeField] AngleLimits m_AngleLimits = new AngleLimits { m_UpperAngle = 359f };

        /// <summary>Whether it holds the other body at <c>connectedAnchor</c>. Set it in the Inspector.</summary>
        public bool useConnectedAnchor { get => m_UseConnectedAnchor; set => Set(ref m_UseConnectedAnchor, value, "useConnectedAnchor"); }

        /// <summary>Whether the motor turns it.</summary>
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }

        /// <summary>
        /// The motor that turns it: the speed to reach, in degrees per second, and the most torque to do it with.
        /// </summary>
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }

        /// <summary>Whether it only turns between its limits.</summary>
        public bool useLimits { get => m_UseLimits; set => Set(ref m_UseLimits, value, "useLimits"); }

        /// <summary>The least and the most it can turn, in degrees.</summary>
        public JointAngleLimits2D limits { get => Of(m_AngleLimits); set => Set(ref m_AngleLimits, Of(value), "limits"); }

        // How the hinge is turned and turns, as the match has it (zero where it hasn't the joint), in degrees
        /// <summary>Not used here: always <c>Inactive</c>. Compare <c>jointAngle</c> with <c>limits</c>.</summary>
        public JointLimitState2D limitState => JointLimitState2D.Inactive;

        /// <summary>The angle between the two bodies that counts as 0, in degrees.</summary>
        public float referenceAngle => Held(out var j) ? Wrap(j.AngleA - j.AngleB) * Degrees : 0f;

        /// <summary>How far it's turned, in degrees.</summary>
        public float jointAngle => Held(out var j) ? AngleOf(j) : 0f;

        /// <summary>How fast it turns, in degrees per second.</summary>
        public float jointSpeed => Held(out var j) ? SpinOf(j) : 0f;

        /// <summary>Not used here: always 0. Read <c>reactionTorque</c>.</summary>
        public float GetMotorTorque(float timeStep) => 0f;
    }
}
#endif
