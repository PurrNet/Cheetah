// Unity's SliderJoint2D for an object whose body is a PurrRigidbody2D: its fields, saved as Unity saves them, and
// its members (PurrJoint2D.cs).

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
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

        public bool autoConfigureAngle { get => m_AutoConfigureAngle; set => Set(ref m_AutoConfigureAngle, value, "autoConfigureAngle"); }
        public float angle { get => m_Angle; set => Set(ref m_Angle, value, "angle"); }
        public bool useMotor { get => m_UseMotor; set => Set(ref m_UseMotor, value, "useMotor"); }
        public JointMotor2D motor { get => Of(m_Motor); set => Set(ref m_Motor, Of(value), "motor"); }
        public bool useLimits { get => m_UseLimits; set => Set(ref m_UseLimits, value, "useLimits"); }
        public JointTranslationLimits2D limits { get => Of(m_TranslationLimits); set => Set(ref m_TranslationLimits, Of(value), "limits"); }

        // How far the slider is along its line and how fast, as the match has it (zero where it hasn't the joint)
        public JointLimitState2D limitState => JointLimitState2D.Inactive;
        public float referenceAngle => Held(out var j) ? Wrap(j.AngleA - j.AngleB) * Degrees : 0f;
        public float jointTranslation => Held(out var j) ? TranslationOf(j) : 0f;
        public float jointSpeed => Held(out var j) ? LinearSpeedOf(j) : 0f;
        public float GetMotorForce(float timeStep) => 0f;
    }
}
#endif
