// The simulation's joints on a GameObject: what Unity's Joint and its kinds are to Unity's physics, for the match's.
// Unity's own Joint requires Unity's Rigidbody on its object, which an object whose body is a PurrRigidbody hasn't, so
// each kind has a twin here, named Purr before Unity's name: PurrHingeJoint, PurrFixedJoint,
// PurrSpringJoint, PurrCharacterJoint, PurrConfigurableJoint, each in a file of its own beside this one. A twin has
// Unity's fields, saved under the names Unity saves its own (m_Anchor, m_UseMotor, m_Limits.min...), so purr unity
// bakes one as it bakes Unity's (compiler/cli/unity_joints.inc, found by its script's GUID: unity_assets.h), and Unity's
// members, so simulated code reaches it as Unity's: `GetComponent<PurrHingeJoint>().useMotor = true`
// (compiler/csharp/Lowering/Lowerer.Unity.Physics.Joints.Code.cs).
//
// In plain C# a member reads what the Inspector has, and what the match alone knows (a hinge's angle, the force a joint
// holds) is the frame's, where the object shows an entity of the running game (IdentityHost.Joint3D), and zero where
// not; a write while the match has the object is left undone and said once (PurrKept).

#if PURR_UNITY_PHYSICS
using System;
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// What every 3D joint shares. A joint holds a <see cref="PurrRigidbody"/> to another one, or to the world, the
    /// same on every machine. It has the members of Unity's joint of the same name. Change it in simulated code.
    /// </summary>
    [RequireComponent(typeof(PurrRigidbody))]
    public abstract class PurrJoint : MonoBehaviour
    {
        [SerializeField] PurrRigidbody m_ConnectedBody;
        [SerializeField] Vector3 m_Anchor;
        [SerializeField] Vector3 m_Axis = Vector3.right;
        [SerializeField] bool m_AutoConfigureConnectedAnchor = true;
        [SerializeField] Vector3 m_ConnectedAnchor;
        [SerializeField] float m_BreakForce = float.PositiveInfinity;
        [SerializeField] float m_BreakTorque = float.PositiveInfinity;
        [SerializeField] bool m_EnableCollision;
        [SerializeField] bool m_EnablePreprocessing = true;
        [SerializeField] float m_MassScale = 1f;
        [SerializeField] float m_ConnectedMassScale = 1f;

        // Unity's values of a joint as Unity saves them in its own joints, which its structs for them aren't saved as
        [Serializable] protected struct Spring { public float spring, damper, targetPosition; }
        [Serializable] protected struct Motor { public float targetVelocity, force; public bool freeSpin; }
        [Serializable] protected struct Limits { public float min, max, bounciness, bounceMinVelocity, contactDistance; }
        [Serializable] protected struct SoftLimit { public float limit, bounciness, contactDistance; }
        [Serializable] protected struct LimitSpring { public float spring, damper; }
        [Serializable] protected struct Drive { public float positionSpring, positionDamper, maximumForce; public bool useAcceleration; }

        protected static JointSpring Of(Spring s) => new JointSpring { spring = s.spring, damper = s.damper, targetPosition = s.targetPosition };
        protected static Spring Of(JointSpring s) => new Spring { spring = s.spring, damper = s.damper, targetPosition = s.targetPosition };
        protected static JointMotor Of(Motor m) => new JointMotor { targetVelocity = m.targetVelocity, force = m.force, freeSpin = m.freeSpin };
        protected static Motor Of(JointMotor m) => new Motor { targetVelocity = m.targetVelocity, force = m.force, freeSpin = m.freeSpin };
        protected static JointLimits Of(Limits l) => new JointLimits { min = l.min, max = l.max, bounciness = l.bounciness, bounceMinVelocity = l.bounceMinVelocity, contactDistance = l.contactDistance };
        protected static Limits Of(JointLimits l) => new Limits { min = l.min, max = l.max, bounciness = l.bounciness, bounceMinVelocity = l.bounceMinVelocity, contactDistance = l.contactDistance };
        protected static SoftJointLimit Of(SoftLimit l) => new SoftJointLimit { limit = l.limit, bounciness = l.bounciness, contactDistance = l.contactDistance };
        protected static SoftLimit Of(SoftJointLimit l) => new SoftLimit { limit = l.limit, bounciness = l.bounciness, contactDistance = l.contactDistance };
        protected static SoftJointLimitSpring Of(LimitSpring s) => new SoftJointLimitSpring { spring = s.spring, damper = s.damper };
        protected static LimitSpring Of(SoftJointLimitSpring s) => new LimitSpring { spring = s.spring, damper = s.damper };
        protected static JointDrive Of(Drive d) => new JointDrive { positionSpring = d.positionSpring, positionDamper = d.positionDamper, maximumForce = d.maximumForce, useAcceleration = d.useAcceleration };
        protected static Drive Of(JointDrive d) => new Drive { positionSpring = d.positionSpring, positionDamper = d.positionDamper, maximumForce = d.maximumForce, useAcceleration = d.useAcceleration };

        // A field set from plain C#, unless the match has the object: then left, and said once (PurrKept)
        protected void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, GetType().Name, member, ref field, value);

        /// <summary>The other body it holds this one to. Null is the world.</summary>
        public PurrRigidbody connectedBody { get => m_ConnectedBody; set => Set(ref m_ConnectedBody, value, "connectedBody"); }

        /// <summary>Where it holds this body, in the object's own space.</summary>
        public Vector3 anchor { get => m_Anchor; set => Set(ref m_Anchor, value, "anchor"); }

        /// <summary>The axis it turns or moves around, in the object's own space.</summary>
        public Vector3 axis { get => m_Axis; set => Set(ref m_Axis, value, "axis"); }

        /// <summary>Whether <c>connectedAnchor</c> follows from where the two bodies start.</summary>
        public bool autoConfigureConnectedAnchor { get => m_AutoConfigureConnectedAnchor; set => Set(ref m_AutoConfigureConnectedAnchor, value, "autoConfigureConnectedAnchor"); }

        /// <summary>
        /// Where it holds the other body, in that object's own space. A place in the world if there's no other body.
        /// </summary>
        public Vector3 connectedAnchor { get => m_ConnectedAnchor; set => Set(ref m_ConnectedAnchor, value, "connectedAnchor"); }

        /// <summary>The force that breaks it. Infinity never does.</summary>
        public float breakForce { get => m_BreakForce; set => Set(ref m_BreakForce, value, "breakForce"); }

        /// <summary>The torque that breaks it. Infinity never does.</summary>
        public float breakTorque { get => m_BreakTorque; set => Set(ref m_BreakTorque, value, "breakTorque"); }

        /// <summary>Whether the two bodies hit each other.</summary>
        public bool enableCollision { get => m_EnableCollision; set => Set(ref m_EnableCollision, value, "enableCollision"); }

        // The package's component of this kind ("Box3D.RevoluteJoint"; null for a configurable joint, whose settings
        // choose it): what the match's joint of it is found by (IdentityHost.Joint3D)
        private protected abstract string Settings { get; }

        // The match's joint of this component, where its object shows an entity of the running game and the joint is
        // there (not broken, not destroyed)
        private protected bool Held(out IdentityJoint3D joint)
        {
            joint = default;
            var host = IdentityHost.Current;
            return host != null && host.Joint3D(this, Settings, out joint);
        }

        // What the joint held its bodies with, as the match has it: over the last step where the joint is measured (a
        // finite Break Force or Torque, or simulated code that reads these: Box3D.Measured, as simulated code reads
        // them), and otherwise as Box3D's last substep left it; zero where the match hasn't the joint
        /// <summary>The force it held the bodies with in the last tick.</summary>
        public Vector3 currentForce => Held(out var j) ? (j.Measured ? j.MeasuredForce : j.Force) : default;

        /// <summary>The torque it held the bodies with in the last tick.</summary>
        public Vector3 currentTorque => Held(out var j) ? (j.Measured ? j.MeasuredTorque : j.Torque) : default;

        // Unity's Joint's members the simulation's joints have nothing for: here so that code written for Unity's says
        // why where it is simulated (PCS0533). The two scales are saved, and purr unity says so of one that isn't 1
        [EditorBrowsable(EditorBrowsableState.Never)] public float massScale { get => m_MassScale; set => Set(ref m_MassScale, value, "massScale"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public float connectedMassScale { get => m_ConnectedMassScale; set => Set(ref m_ConnectedMassScale, value, "connectedMassScale"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool enablePreprocessing { get => m_EnablePreprocessing; set => Set(ref m_EnablePreprocessing, value, "enablePreprocessing"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool autoConfigureConnectedOrientation { get => true; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public Quaternion connectedOrientation { get => Quaternion.identity; set { } }
    }
}
#endif
