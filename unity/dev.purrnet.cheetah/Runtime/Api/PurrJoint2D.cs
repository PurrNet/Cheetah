// The simulation's 2D joints on a GameObject: what Unity's Joint2D and its kinds are to Unity's 2D physics, for the
// match's. Unity's own Joint2D requires Unity's Rigidbody2D on its object, which an object whose body is a
// PurrRigidbody2D hasn't, so each kind has a twin, named Purr before Unity's name:
// PurrHingeJoint2D, PurrFixedJoint2D, PurrDistanceJoint2D, PurrSpringJoint2D, PurrSliderJoint2D, PurrWheelJoint2D,
// PurrFrictionJoint2D, each in a file of its own beside this one. A twin has Unity's fields, saved under the names
// Unity saves its own (m_ConnectedRigidBody, m_Motor.m_MotorSpeed...), so purr unity bakes one as it bakes Unity's
// (compiler/cli/unity_joints2d.inc, found by its script's GUID: unity_assets.h), and Unity's members.
//
// Simulated code reaches one as Unity's code does (`GetComponent<PurrHingeJoint2D>()`, lowered by
// compiler/csharp/Lowering/Lowerer.Unity.Physics2D.Joints.cs). In plain C# a member reads what the Inspector has, and
// what the match alone knows (a hinge's angle, a joint's reaction) is the frame's, where the object shows an entity of
// the running game (IdentityHost.Joint2D), and zero where not; a write while the match has the object is left undone
// and said once (PurrKept).

#if PURR_UNITY_PHYSICS2D
using System;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// What every 2D joint shares. A joint holds a <see cref="PurrRigidbody2D"/> to another one, or to the world, the
    /// same on every machine. It has the members of Unity's joint of the same name. Change it in simulated code.
    /// </summary>
    [RequireComponent(typeof(PurrRigidbody2D))]
    public abstract class PurrJoint2D : MonoBehaviour
    {
        [SerializeField] bool m_EnableCollision;
        [SerializeField] PurrRigidbody2D m_ConnectedRigidBody;
        [SerializeField] float m_BreakForce = float.PositiveInfinity;
        [SerializeField] float m_BreakTorque = float.PositiveInfinity;
        [SerializeField] JointBreakAction2D m_BreakAction = JointBreakAction2D.Destroy;

        // Unity's values of a 2D joint as Unity saves them in its own joints
        [Serializable] protected struct Motor { public float m_MotorSpeed, m_MaximumMotorForce; }
        [Serializable] protected struct AngleLimits { public float m_LowerAngle, m_UpperAngle; }
        [Serializable] protected struct TranslationLimits { public float m_LowerTranslation, m_UpperTranslation; }
        [Serializable] protected struct Suspension { public float m_DampingRatio, m_Frequency, m_Angle; }

        protected static JointMotor2D Of(Motor m) => new JointMotor2D { motorSpeed = m.m_MotorSpeed, maxMotorTorque = m.m_MaximumMotorForce };
        protected static Motor Of(JointMotor2D m) => new Motor { m_MotorSpeed = m.motorSpeed, m_MaximumMotorForce = m.maxMotorTorque };
        protected static JointAngleLimits2D Of(AngleLimits l) => new JointAngleLimits2D { min = l.m_LowerAngle, max = l.m_UpperAngle };
        protected static AngleLimits Of(JointAngleLimits2D l) => new AngleLimits { m_LowerAngle = l.min, m_UpperAngle = l.max };
        protected static JointTranslationLimits2D Of(TranslationLimits l) => new JointTranslationLimits2D { min = l.m_LowerTranslation, max = l.m_UpperTranslation };
        protected static TranslationLimits Of(JointTranslationLimits2D l) => new TranslationLimits { m_LowerTranslation = l.min, m_UpperTranslation = l.max };
        protected static JointSuspension2D Of(Suspension s) => new JointSuspension2D { dampingRatio = s.m_DampingRatio, frequency = s.m_Frequency, angle = s.m_Angle };
        protected static Suspension Of(JointSuspension2D s) => new Suspension { m_DampingRatio = s.dampingRatio, m_Frequency = s.frequency, m_Angle = s.angle };

        // Here so that the Inspector shows the tick Unity's joints have, which purr unity reads: a joint unticked isn't
        // baked
        protected virtual void OnEnable() { }

        // A field set from plain C#, unless the match has the object: then left, and said once (PurrKept)
        protected void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, GetType().Name, member, ref field, value);

        /// <summary>The body on this object.</summary>
        public PurrRigidbody2D attachedRigidbody => GetComponent<PurrRigidbody2D>();

        /// <summary>The other body it holds this one to. Null is the world.</summary>
        public PurrRigidbody2D connectedBody { get => m_ConnectedRigidBody; set => Set(ref m_ConnectedRigidBody, value, "connectedBody"); }

        /// <summary>Whether the two bodies hit each other.</summary>
        public bool enableCollision { get => m_EnableCollision; set => Set(ref m_EnableCollision, value, "enableCollision"); }

        /// <summary>The force that breaks it. Infinity never does.</summary>
        public float breakForce { get => m_BreakForce; set => Set(ref m_BreakForce, value, "breakForce"); }

        /// <summary>The torque that breaks it. Infinity never does.</summary>
        public float breakTorque { get => m_BreakTorque; set => Set(ref m_BreakTorque, value, "breakTorque"); }

        /// <summary>
        /// What happens when it breaks: nothing, only your code is told, the joint is turned off, or the joint is
        /// destroyed. Set it in the Inspector.
        /// </summary>
        public JointBreakAction2D breakAction { get => m_BreakAction; set => Set(ref m_BreakAction, value, "breakAction"); }

        // The package's component of this kind ("Box2D.RevoluteJoint"), and of a distance joint whether it's a spring's
        // (1) or not (0): what the match's joint of it is found by (IdentityHost.Joint2D)
        private protected abstract string Settings { get; }
        private protected virtual int Sprung => -1;

        // The match's joint of this component, where its object shows an entity of the running game and the joint is
        // there (not broken, not destroyed)
        private protected bool Held(out IdentityJoint2D joint)
        {
            joint = default;
            var host = IdentityHost.Current;
            return host != null && host.Joint2D(this, Settings, Sprung, out joint);
        }

        private protected const float Degrees = 57.2957795f;

        // An angle in radians as one from -pi to pi
        private protected static float Wrap(float radians) => MathF.Atan2(MathF.Sin(radians), MathF.Cos(radians));

        // The connected end's turn from the object's frame, in degrees (a hinge's jointAngle), and how fast
        private protected static float AngleOf(in IdentityJoint2D j) => Wrap(j.B.Angle + j.AngleB - j.A.Angle - j.AngleA) * Degrees;
        private protected static float SpinOf(in IdentityJoint2D j) => (j.B.Spin - j.A.Spin) * Degrees;

        // How far the connected end is along the joint's line on the object's body, and how fast, as Box2D works them out
        // (a slider's and a wheel's)
        private protected static float TranslationOf(in IdentityJoint2D j) => Along(j, out _, out _, out _, out _, out _, out _);

        private protected static float LinearSpeedOf(in IdentityJoint2D j)
        {
            Along(j, out var dx, out var dy, out var ax, out var ay, out var rAx, out var rAy);
            float rBx = Turned(j.B.Angle, j.AnchorB, out var rBy);
            float vAx = j.A.Velocity.x - j.A.Spin * rAy, vAy = j.A.Velocity.y + j.A.Spin * rAx;
            float vBx = j.B.Velocity.x - j.B.Spin * rBy, vBy = j.B.Velocity.y + j.B.Spin * rBx;
            return dx * -j.A.Spin * ay + dy * j.A.Spin * ax + ax * (vBx - vAx) + ay * (vBy - vAy);
        }

        static float Along(in IdentityJoint2D j, out float dx, out float dy, out float ax, out float ay, out float rAx, out float rAy)
        {
            rAx = Turned(j.A.Angle, j.AnchorA, out rAy);
            float rBx = Turned(j.B.Angle, j.AnchorB, out var rBy);
            dx = j.B.Position.x + rBx - j.A.Position.x - rAx;
            dy = j.B.Position.y + rBy - j.A.Position.y - rAy;
            ax = MathF.Cos(j.A.Angle + j.AngleA);
            ay = MathF.Sin(j.A.Angle + j.AngleA);
            return dx * ax + dy * ay;
        }

        static float Turned(float angle, Vector2 v, out float y)
        {
            float c = MathF.Cos(angle), s = MathF.Sin(angle);
            y = s * v.x + c * v.y;
            return c * v.x - s * v.y;
        }

        // What the joint held its bodies with over the match's last step; zero where the match hasn't it. The step is
        // the match's, whatever `timeStep` says
        /// <summary>The force it held the bodies with in the last tick.</summary>
        public Vector2 reactionForce => Held(out var j) ? j.Force : default;

        /// <summary>The torque it held the bodies with in the last tick.</summary>
        public float reactionTorque => Held(out var j) ? j.Torque : 0f;

        /// <summary>The same as <c>reactionForce</c>, which simulated code reads instead.</summary>
        public Vector2 GetReactionForce(float timeStep) => reactionForce;

        /// <summary>The same as <c>reactionTorque</c>, which simulated code reads instead.</summary>
        public float GetReactionTorque(float timeStep) => reactionTorque;
    }

    /// <summary>What the 2D joints that hold a point of each body share. Every joint here does.</summary>
    public abstract class PurrAnchoredJoint2D : PurrJoint2D
    {
        [SerializeField] bool m_AutoConfigureConnectedAnchor = true;
        [SerializeField] Vector2 m_Anchor;
        [SerializeField] Vector2 m_ConnectedAnchor;

        /// <summary>Where it holds this body, in the object's own space. Set it in the Inspector.</summary>
        public Vector2 anchor { get => m_Anchor; set => Set(ref m_Anchor, value, "anchor"); }

        /// <summary>
        /// Where it holds the other body, in that object's own space. A place in the world if there's no other body.
        /// Set it in the Inspector.
        /// </summary>
        public Vector2 connectedAnchor { get => m_ConnectedAnchor; set => Set(ref m_ConnectedAnchor, value, "connectedAnchor"); }

        /// <summary>
        /// Whether <c>connectedAnchor</c> follows from where the two bodies start. Set it in the Inspector.
        /// </summary>
        public bool autoConfigureConnectedAnchor { get => m_AutoConfigureConnectedAnchor; set => Set(ref m_AutoConfigureConnectedAnchor, value, "autoConfigureConnectedAnchor"); }
    }
}
#endif
