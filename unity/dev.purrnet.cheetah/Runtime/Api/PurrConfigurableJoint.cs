// Unity's ConfigurableJoint for an object whose body is a PurrRigidbody: its fields, saved as Unity saves them, and
// its members (PurrJoint.cs). purr unity joins one by its six motions, and simulated code reaches its drives.

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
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
        public Vector3 targetPosition { get => m_TargetPosition; set => Set(ref m_TargetPosition, value, "targetPosition"); }
        public Vector3 targetVelocity { get => m_TargetVelocity; set => Set(ref m_TargetVelocity, value, "targetVelocity"); }
        public Quaternion targetRotation { get => m_TargetRotation; set => Set(ref m_TargetRotation, value, "targetRotation"); }
        public Vector3 targetAngularVelocity { get => m_TargetAngularVelocity; set => Set(ref m_TargetAngularVelocity, value, "targetAngularVelocity"); }
        public RotationDriveMode rotationDriveMode { get => m_RotationDriveMode; set => Set(ref m_RotationDriveMode, value, "rotationDriveMode"); }
        public JointDrive xDrive { get => Of(m_XDrive); set => Set(ref m_XDrive, Of(value), "xDrive"); }
        public JointDrive yDrive { get => Of(m_YDrive); set => Set(ref m_YDrive, Of(value), "yDrive"); }
        public JointDrive zDrive { get => Of(m_ZDrive); set => Set(ref m_ZDrive, Of(value), "zDrive"); }
        public JointDrive angularXDrive { get => Of(m_AngularXDrive); set => Set(ref m_AngularXDrive, Of(value), "angularXDrive"); }
        public JointDrive angularYZDrive { get => Of(m_AngularYZDrive); set => Set(ref m_AngularYZDrive, Of(value), "angularYZDrive"); }
        public JointDrive slerpDrive { get => Of(m_SlerpDrive); set => Set(ref m_SlerpDrive, Of(value), "slerpDrive"); }

        // What says which joint it is, which purr unity reads from the Inspector's and simulated code doesn't reach
        // (PCS0533 there)
        public Vector3 secondaryAxis { get => m_SecondaryAxis; set => Set(ref m_SecondaryAxis, value, "secondaryAxis"); }
        public ConfigurableJointMotion xMotion { get => m_XMotion; set => Set(ref m_XMotion, value, "xMotion"); }
        public ConfigurableJointMotion yMotion { get => m_YMotion; set => Set(ref m_YMotion, value, "yMotion"); }
        public ConfigurableJointMotion zMotion { get => m_ZMotion; set => Set(ref m_ZMotion, value, "zMotion"); }
        public ConfigurableJointMotion angularXMotion { get => m_AngularXMotion; set => Set(ref m_AngularXMotion, value, "angularXMotion"); }
        public ConfigurableJointMotion angularYMotion { get => m_AngularYMotion; set => Set(ref m_AngularYMotion, value, "angularYMotion"); }
        public ConfigurableJointMotion angularZMotion { get => m_AngularZMotion; set => Set(ref m_AngularZMotion, value, "angularZMotion"); }
        public SoftJointLimitSpring linearLimitSpring { get => Of(m_LinearLimitSpring); set => Set(ref m_LinearLimitSpring, Of(value), "linearLimitSpring"); }
        public SoftJointLimit linearLimit { get => Of(m_LinearLimit); set => Set(ref m_LinearLimit, Of(value), "linearLimit"); }
        public SoftJointLimitSpring angularXLimitSpring { get => Of(m_AngularXLimitSpring); set => Set(ref m_AngularXLimitSpring, Of(value), "angularXLimitSpring"); }
        public SoftJointLimit lowAngularXLimit { get => Of(m_LowAngularXLimit); set => Set(ref m_LowAngularXLimit, Of(value), "lowAngularXLimit"); }
        public SoftJointLimit highAngularXLimit { get => Of(m_HighAngularXLimit); set => Set(ref m_HighAngularXLimit, Of(value), "highAngularXLimit"); }
        public SoftJointLimitSpring angularYZLimitSpring { get => Of(m_AngularYZLimitSpring); set => Set(ref m_AngularYZLimitSpring, Of(value), "angularYZLimitSpring"); }
        public SoftJointLimit angularYLimit { get => Of(m_AngularYLimit); set => Set(ref m_AngularYLimit, Of(value), "angularYLimit"); }
        public SoftJointLimit angularZLimit { get => Of(m_AngularZLimit); set => Set(ref m_AngularZLimit, Of(value), "angularZLimit"); }
        public JointProjectionMode projectionMode { get => m_ProjectionMode; set => Set(ref m_ProjectionMode, value, "projectionMode"); }
        public float projectionDistance { get => m_ProjectionDistance; set => Set(ref m_ProjectionDistance, value, "projectionDistance"); }
        public float projectionAngle { get => m_ProjectionAngle; set => Set(ref m_ProjectionAngle, value, "projectionAngle"); }
        public bool configuredInWorldSpace { get => m_ConfiguredInWorldSpace; set => Set(ref m_ConfiguredInWorldSpace, value, "configuredInWorldSpace"); }
        public bool swapBodies { get => m_SwapBodies; set => Set(ref m_SwapBodies, value, "swapBodies"); }
    }
}
#endif
