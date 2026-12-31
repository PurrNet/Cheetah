// Unity's ConfigurableJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and
// its members (PurrJoint.cs). purr unity joins one by its six motions, and simulated code reaches its drives.

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A joint you set up in the Inspector: which ways the body can move and turn, how far, and what drives it.
    /// Simulated code changes its drives and their targets. The rest is set in the Inspector.
    /// </summary>
    [AddComponentMenu("PurrNet Cheetah/Purr Configurable Joint")]
    public sealed class PurrConfigurableJoint : PurrJoint
    {
        // Its kind is its settings' (a weld, a hinge, a ball, a slider, a distance or a filter: unity_joints.inc), so
        // its joint is found among all the object's (IdentityHost.Joint3D)
        private protected override string Settings => null;
        [SerializeField] Vector3 m_SecondaryAxis = Vector3.up;
        [SerializeField] ConfigurableJointMotion m_XMotion = ConfigurableJointMotion.Free;
        [SerializeField] ConfigurableJointMotion m_YMotion = ConfigurableJointMotion.Free;
        [SerializeField] ConfigurableJointMotion m_ZMotion = ConfigurableJointMotion.Free;
        [SerializeField] ConfigurableJointMotion m_AngularXMotion = ConfigurableJointMotion.Free;
        [SerializeField] ConfigurableJointMotion m_AngularYMotion = ConfigurableJointMotion.Free;
        [SerializeField] ConfigurableJointMotion m_AngularZMotion = ConfigurableJointMotion.Free;
        [SerializeField] LimitSpring m_LinearLimitSpring;
        [SerializeField] SoftLimit m_LinearLimit;
        [SerializeField] LimitSpring m_AngularXLimitSpring;
        [SerializeField] SoftLimit m_LowAngularXLimit;
        [SerializeField] SoftLimit m_HighAngularXLimit;
        [SerializeField] LimitSpring m_AngularYZLimitSpring;
        [SerializeField] SoftLimit m_AngularYLimit;
        [SerializeField] SoftLimit m_AngularZLimit;
        [SerializeField] Vector3 m_TargetPosition;
        [SerializeField] Vector3 m_TargetVelocity;
        [SerializeField] Drive m_XDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] Drive m_YDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] Drive m_ZDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] Quaternion m_TargetRotation = Quaternion.identity;
        [SerializeField] Vector3 m_TargetAngularVelocity;
        [SerializeField] RotationDriveMode m_RotationDriveMode;
        [SerializeField] Drive m_AngularXDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] Drive m_AngularYZDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] Drive m_SlerpDrive = new Drive { maximumForce = float.MaxValue };
        [SerializeField] JointProjectionMode m_ProjectionMode;
        [SerializeField] float m_ProjectionDistance = 0.1f;
        [SerializeField] float m_ProjectionAngle = 180f;
        [SerializeField] bool m_ConfiguredInWorldSpace;
        [SerializeField] bool m_SwapBodies;

        // The drives, which simulated code reaches
        /// <summary>
        /// Where its drives move the body to, from where it started. Like in Unity, the body goes the other way from
        /// it.
        /// </summary>
        public Vector3 targetPosition { get => m_TargetPosition; set => Set(ref m_TargetPosition, value, "targetPosition"); }

        /// <summary>How fast its drives move the body.</summary>
        public Vector3 targetVelocity { get => m_TargetVelocity; set => Set(ref m_TargetVelocity, value, "targetVelocity"); }

        /// <summary>The rotation its drives turn the body to.</summary>
        public Quaternion targetRotation { get => m_TargetRotation; set => Set(ref m_TargetRotation, value, "targetRotation"); }

        /// <summary>How fast its drives turn the body.</summary>
        public Vector3 targetAngularVelocity { get => m_TargetAngularVelocity; set => Set(ref m_TargetAngularVelocity, value, "targetAngularVelocity"); }

        /// <summary>
        /// Whether <c>slerpDrive</c> turns the body, or <c>angularXDrive</c> and <c>angularYZDrive</c> do.
        /// </summary>
        public RotationDriveMode rotationDriveMode { get => m_RotationDriveMode; set => Set(ref m_RotationDriveMode, value, "rotationDriveMode"); }

        /// <summary>What moves the body along its x.</summary>
        public JointDrive xDrive { get => Of(m_XDrive); set => Set(ref m_XDrive, Of(value), "xDrive"); }

        /// <summary>What moves the body along its y.</summary>
        public JointDrive yDrive { get => Of(m_YDrive); set => Set(ref m_YDrive, Of(value), "yDrive"); }

        /// <summary>What moves the body along its z.</summary>
        public JointDrive zDrive { get => Of(m_ZDrive); set => Set(ref m_ZDrive, Of(value), "zDrive"); }

        /// <summary>What turns the body around its x.</summary>
        public JointDrive angularXDrive { get => Of(m_AngularXDrive); set => Set(ref m_AngularXDrive, Of(value), "angularXDrive"); }

        /// <summary>What turns the body around its y and z.</summary>
        public JointDrive angularYZDrive { get => Of(m_AngularYZDrive); set => Set(ref m_AngularYZDrive, Of(value), "angularYZDrive"); }

        /// <summary>What turns the body around all its axes together.</summary>
        public JointDrive slerpDrive { get => Of(m_SlerpDrive); set => Set(ref m_SlerpDrive, Of(value), "slerpDrive"); }

        // What says which joint it is, which purr unity reads from the Inspector's and simulated code doesn't reach
        // (PCS0533 there)
        /// <summary>The joint's y axis. <c>axis</c> is its x.</summary>
        public Vector3 secondaryAxis { get => m_SecondaryAxis; set => Set(ref m_SecondaryAxis, value, "secondaryAxis"); }

        /// <summary>Whether the body can move along x: freely, up to <c>linearLimit</c>, or not at all.</summary>
        public ConfigurableJointMotion xMotion { get => m_XMotion; set => Set(ref m_XMotion, value, "xMotion"); }

        /// <summary>Whether the body can move along y: freely, up to <c>linearLimit</c>, or not at all.</summary>
        public ConfigurableJointMotion yMotion { get => m_YMotion; set => Set(ref m_YMotion, value, "yMotion"); }

        /// <summary>Whether the body can move along z: freely, up to <c>linearLimit</c>, or not at all.</summary>
        public ConfigurableJointMotion zMotion { get => m_ZMotion; set => Set(ref m_ZMotion, value, "zMotion"); }

        /// <summary>Whether the body can turn around x: freely, between its two limits, or not at all.</summary>
        public ConfigurableJointMotion angularXMotion { get => m_AngularXMotion; set => Set(ref m_AngularXMotion, value, "angularXMotion"); }

        /// <summary>Whether the body can turn around y: freely, up to <c>angularYLimit</c>, or not at all.</summary>
        public ConfigurableJointMotion angularYMotion { get => m_AngularYMotion; set => Set(ref m_AngularYMotion, value, "angularYMotion"); }

        /// <summary>Whether the body can turn around z: freely, up to <c>angularZLimit</c>, or not at all.</summary>
        public ConfigurableJointMotion angularZMotion { get => m_AngularZMotion; set => Set(ref m_AngularZMotion, value, "angularZMotion"); }

        /// <summary>Not used here: the limit is always a hard stop.</summary>
        public SoftJointLimitSpring linearLimitSpring { get => Of(m_LinearLimitSpring); set => Set(ref m_LinearLimitSpring, Of(value), "linearLimitSpring"); }

        /// <summary>How far the body can move from the joint's middle.</summary>
        public SoftJointLimit linearLimit { get => Of(m_LinearLimit); set => Set(ref m_LinearLimit, Of(value), "linearLimit"); }

        /// <summary>Not used here: the limits are always hard stops.</summary>
        public SoftJointLimitSpring angularXLimitSpring { get => Of(m_AngularXLimitSpring); set => Set(ref m_AngularXLimitSpring, Of(value), "angularXLimitSpring"); }

        /// <summary>The least the body can turn around x, in degrees.</summary>
        public SoftJointLimit lowAngularXLimit { get => Of(m_LowAngularXLimit); set => Set(ref m_LowAngularXLimit, Of(value), "lowAngularXLimit"); }

        /// <summary>The most the body can turn around x, in degrees.</summary>
        public SoftJointLimit highAngularXLimit { get => Of(m_HighAngularXLimit); set => Set(ref m_HighAngularXLimit, Of(value), "highAngularXLimit"); }

        /// <summary>Not used here: the limits are always hard stops.</summary>
        public SoftJointLimitSpring angularYZLimitSpring { get => Of(m_AngularYZLimitSpring); set => Set(ref m_AngularYZLimitSpring, Of(value), "angularYZLimitSpring"); }

        /// <summary>How far the body can turn around y to either side, in degrees.</summary>
        public SoftJointLimit angularYLimit { get => Of(m_AngularYLimit); set => Set(ref m_AngularYLimit, Of(value), "angularYLimit"); }

        /// <summary>How far the body can turn around z to either side, in degrees.</summary>
        public SoftJointLimit angularZLimit { get => Of(m_AngularZLimit); set => Set(ref m_AngularZLimit, Of(value), "angularZLimit"); }

        /// <summary>Not used here.</summary>
        public JointProjectionMode projectionMode { get => m_ProjectionMode; set => Set(ref m_ProjectionMode, value, "projectionMode"); }

        /// <summary>Not used here.</summary>
        public float projectionDistance { get => m_ProjectionDistance; set => Set(ref m_ProjectionDistance, value, "projectionDistance"); }

        /// <summary>Not used here.</summary>
        public float projectionAngle { get => m_ProjectionAngle; set => Set(ref m_ProjectionAngle, value, "projectionAngle"); }

        /// <summary>Not used here: the targets are always in the joint's own axes.</summary>
        public bool configuredInWorldSpace { get => m_ConfiguredInWorldSpace; set => Set(ref m_ConfiguredInWorldSpace, value, "configuredInWorldSpace"); }

        /// <summary>Whether its targets move the body the other way round.</summary>
        public bool swapBodies { get => m_SwapBodies; set => Set(ref m_SwapBodies, value, "swapBodies"); }
    }
}
#endif
