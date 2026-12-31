// Unity's CharacterJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and its
// members (PurrJoint.cs).

#if PURR_UNITY_PHYSICS
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Lets a body swing and twist around a point, like a shoulder. Ragdolls use it.</summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Character Joint")]
    public sealed class PurrCharacterJoint : PurrJoint
    {
        private protected override string Settings => "Box3D.SphericalJoint";
        [SerializeField] Vector3 m_SwingAxis = Vector3.up;
        [SerializeField] LimitSpring m_TwistLimitSpring;
        [SerializeField] SoftLimit m_LowTwistLimit = new SoftLimit { limit = -20f };
        [SerializeField] SoftLimit m_HighTwistLimit = new SoftLimit { limit = 70f };
        [SerializeField] LimitSpring m_SwingLimitSpring;
        [SerializeField] SoftLimit m_Swing1Limit = new SoftLimit { limit = 40f };
        [SerializeField] SoftLimit m_Swing2Limit = new SoftLimit { limit = 40f };
        [SerializeField] bool m_EnableProjection;
        [SerializeField] float m_ProjectionDistance = 0.1f;
        [SerializeField] float m_ProjectionAngle = 180f;

        /// <summary>The axis it swings around, in the object's own space.</summary>
        public Vector3 swingAxis { get => m_SwingAxis; set => Set(ref m_SwingAxis, value, "swingAxis"); }

        /// <summary>The least it can twist around <c>axis</c>, in degrees.</summary>
        public SoftJointLimit lowTwistLimit { get => Of(m_LowTwistLimit); set => Set(ref m_LowTwistLimit, Of(value), "lowTwistLimit"); }

        /// <summary>The most it can twist around <c>axis</c>, in degrees.</summary>
        public SoftJointLimit highTwistLimit { get => Of(m_HighTwistLimit); set => Set(ref m_HighTwistLimit, Of(value), "highTwistLimit"); }

        /// <summary>How far it can swing any way, in degrees. No more than 90.</summary>
        public SoftJointLimit swing1Limit { get => Of(m_Swing1Limit); set => Set(ref m_Swing1Limit, Of(value), "swing1Limit"); }

        /// <summary>The same limit as <c>swing1Limit</c>: the one you set last counts for both.</summary>
        public SoftJointLimit swing2Limit { get => Of(m_Swing2Limit); set => Set(ref m_Swing2Limit, Of(value), "swing2Limit"); }

        // Springs on the limits and PhysX's projection, which the simulation's joint has nothing for (PCS0533 where it
        // is simulated)
        [EditorBrowsable(EditorBrowsableState.Never)] public SoftJointLimitSpring twistLimitSpring { get => Of(m_TwistLimitSpring); set => Set(ref m_TwistLimitSpring, Of(value), "twistLimitSpring"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public SoftJointLimitSpring swingLimitSpring { get => Of(m_SwingLimitSpring); set => Set(ref m_SwingLimitSpring, Of(value), "swingLimitSpring"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool enableProjection { get => m_EnableProjection; set => Set(ref m_EnableProjection, value, "enableProjection"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public float projectionDistance { get => m_ProjectionDistance; set => Set(ref m_ProjectionDistance, value, "projectionDistance"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public float projectionAngle { get => m_ProjectionAngle; set => Set(ref m_ProjectionAngle, value, "projectionAngle"); }
    }
}
#endif
