// Unity's SliderJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Lets a body slide along a line, like a lift.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Slider Joint 2D")]
    public sealed class PurrSliderJoint2D : PurrAnchoredJoint2D
    {
        private protected override string Settings => "Box2D.PrismaticJoint";
        [SerializeField] bool m_AutoConfigureAngle = true;
        [SerializeField] float m_Angle;
        [SerializeField] bool m_UseMotor;
        [SerializeField] Motor m_Motor = new Motor { m_MaximumMotorForce = 10000f };
        [SerializeField] bool m_UseLimits;
        [SerializeField] TranslationLimits m_TranslationLimits;

        /// <summary>Whether <c>angle</c> follows from where the two bodies start. Set it in the Inspector.</summary>
        public bool autoConfigureAngle { get => m_AutoConfigureAngle; set => Set(ref m_AutoConfigureAngle, value, "autoConfigureAngle"); }

        /// <summary>The line's angle, in degrees. Set it in the Inspector.</summary>
        public float angle { get => m_Angle; set => Set(ref m_Angle, value, "angle"); }

        /// <summary>Whether the motor moves it.</summary>
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }

        /// <summary>
        /// The motor that moves it: the speed to reach, in units per second, and the most force to do it with.
        /// </summary>
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }

        /// <summary>Whether it only slides between its limits.</summary>
        public bool useLimits { get => m_UseLimits; set => Set(ref m_UseLimits, value, "useLimits"); }

        /// <summary>The least and the most it can slide.</summary>
        public JointTranslationLimits2D limits { get => Of(m_TranslationLimits); set => Set(ref m_TranslationLimits, Of(value), "limits"); }

        // How far the slider is along its line and how fast, as the match has it (zero where it hasn't the joint)
        /// <summary>Not used here: always <c>Inactive</c>. Compare <c>jointTranslation</c> with <c>limits</c>.</summary>
        public JointLimitState2D limitState => JointLimitState2D.Inactive;

        /// <summary>The angle between the two bodies that it keeps, in degrees.</summary>
        public float referenceAngle => Held(out var j) ? Wrap(j.AngleA - j.AngleB) * Degrees : 0f;

        /// <summary>
        /// How far it has slid. Below 0 when the body moved along the line, and above 0 when it moved back.
        /// </summary>
        public float jointTranslation => Held(out var j) ? TranslationOf(j) : 0f;

        /// <summary>How fast it slides, in units per second.</summary>
        public float jointSpeed => Held(out var j) ? LinearSpeedOf(j) : 0f;

        /// <summary>Not used here: always 0. Read <c>reactionForce</c>.</summary>
        public float GetMotorForce(float timeStep) => 0f;
    }
}
#endif
