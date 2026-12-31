// The simulation's character controller on a GameObject: what Unity's CharacterController is to Unity's physics, for
// the match's. An object with one is an entity whose capsule mover runs inside the simulation's Box3D physics
// (compiler/cli/unity_physics.inc, physics_controller_write), with no PhysX collider on Unity's side and a Rewind
// toggle for lag-compensated PurrPhysics.Rewind queries. Simulated code moves it (Lowerer.Unity.Controller.cs). Plain
// C# reads the match's through it as the frame has it (Runtime/CSharp/PurrControllersShown.cs); what it writes while the
// match has the object changes nothing of the match and is said once a member, and outside a match sets what the
// Inspector shows.
//
// purr finds it by its script's GUID (this file's .meta: PURR_CHARACTER_CONTROLLER_GUID in compiler/cli/unity_assets.h),
// and reads its fields by the names Unity's CharacterController saves its own under.

#if PURR_UNITY_PHYSICS
using System;
using System.ComponentModel;
using UnityEngine;
using Component = UnityEngine.Component;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A character that walks, climbs steps and slides along walls, the same on every machine. It has the members of
    /// Unity's CharacterController. Move it in simulated code: plain C# can only read it while a match runs.
    /// </summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Character Controller")]
    public sealed class PurrCharacterController : MonoBehaviour
    {
        [SerializeField] float m_SlopeLimit = 45f;
        [SerializeField] float m_StepOffset = 0.3f;
        [SerializeField] float m_SkinWidth = 0.08f;
        [SerializeField] float m_MinMoveDistance = 0.001f;
        [SerializeField] Vector3 m_Center;
        [SerializeField] float m_Radius = 0.5f;
        [SerializeField] float m_Height = 2f;
        [SerializeField] bool m_DetectCollisions = true;
        [Tooltip("Keep this character's collider history for lag-compensated PurrPhysics.Rewind queries. Needs Max rewind in Project Settings > PurrNet Cheetah > Match.")]
        [SerializeField] bool m_Rewind;

        [NonSerialized] internal Component Entity; // Its object's PurrEntity, once found (PurrControllersShown)

        void OnEnable() { } // A script with one has its checkbox in the Inspector, which the bake reads

        void OnValidate()
        {
            m_SlopeLimit = Mathf.Clamp(m_SlopeLimit, 0f, 90f);
            m_StepOffset = Mathf.Max(0f, m_StepOffset);
            m_SkinWidth = Mathf.Max(0.0001f, m_SkinWidth);
            m_MinMoveDistance = Mathf.Max(0f, m_MinMoveDistance);
            m_Radius = Mathf.Max(0f, m_Radius);
            m_Height = Mathf.Max(0f, m_Height);
        }

        bool Shown(out IdentityBody body)
        {
            body = default;
            var host = IdentityHost.Current;
            return host != null && host.Body(this, out body);
        }

        // The match's controller of this object, and its capsule, where the object shows an entity of the running game
        bool Shown(out IdentityController controller)
        {
            controller = default;
            var host = IdentityHost.Current;
            return host != null && host.Controller(this, out controller);
        }

        bool Shown(out IdentityControllerSize size)
        {
            size = default;
            var host = IdentityHost.Current;
            return host != null && host.ControllerSize(this, out size);
        }

        bool Kept(string member, bool call = true) => PurrKept.Kept(this, "PurrCharacterController", member, call);
        void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, "PurrCharacterController", member, ref field, value);

        /// <summary>Whether it can move and be hit.</summary>
        public new bool enabled { get => Shown(out IdentityController c) ? c.Enabled : base.enabled; set { if (!Kept("enabled", false)) base.enabled = value; } }

        /// <summary>The steepest slope it can walk up, in degrees.</summary>
        public float slopeLimit { get => Shown(out IdentityController c) ? c.SlopeLimit : m_SlopeLimit; set => Set(ref m_SlopeLimit, value, "slopeLimit"); }

        /// <summary>The highest step it walks up without a jump.</summary>
        public float stepOffset { get => Shown(out IdentityController c) ? c.StepOffset : m_StepOffset; set => Set(ref m_StepOffset, value, "stepOffset"); }

        /// <summary>How far it keeps from what it touches, so it doesn't get stuck.</summary>
        public float skinWidth { get => Shown(out IdentityController c) ? c.SkinWidth : m_SkinWidth; set => Set(ref m_SkinWidth, value, "skinWidth"); }

        /// <summary>The shortest move it makes. A shorter one is left out.</summary>
        public float minMoveDistance { get => Shown(out IdentityController c) ? c.MinMoveDistance : m_MinMoveDistance; set => Set(ref m_MinMoveDistance, value, "minMoveDistance"); }

        /// <summary>The middle of its capsule, in the object's own space.</summary>
        public Vector3 center { get => Shown(out IdentityControllerSize s) ? s.CenterOfObject : m_Center; set => Set(ref m_Center, value, "center"); }

        /// <summary>Its capsule's radius.</summary>
        public float radius { get => Shown(out IdentityControllerSize s) ? s.RadiusOfObject : m_Radius; set => Set(ref m_Radius, value, "radius"); }

        /// <summary>Its capsule's height, with the round ends.</summary>
        public float height { get => Shown(out IdentityControllerSize s) ? s.HeightOfObject : m_Height; set => Set(ref m_Height, value, "height"); }

        /// <summary>Whether other bodies and queries can hit it.</summary>
        public bool detectCollisions { get => Shown(out IdentityController c) ? c.DetectCollisions : m_DetectCollisions; set => Set(ref m_DetectCollisions, value, "detectCollisions"); }

        /// <summary>
        /// Whether the match keeps where it was, so <c>PurrPhysics.Rewind</c> can check a shot against what the player
        /// saw. Needs the <c>maxRewind</c> setting.
        /// </summary>
        public bool rewind { get => Shown(out IdentityBody b) ? b.Rewind : m_Rewind; set => Set(ref m_Rewind, value, "rewind"); }

        // What the last Move of the match left
        /// <summary>How fast its last move went, in units per second, after walls and steps.</summary>
        public Vector3 velocity => Shown(out IdentityController c) ? c.Velocity : default;

        /// <summary>Whether its last move ended on the ground.</summary>
        public bool isGrounded => (collisionFlags & CollisionFlags.Below) != 0;

        /// <summary>Which sides its last move touched something with.</summary>
        public CollisionFlags collisionFlags => Shown(out IdentityController c) ? c.Flags : CollisionFlags.None;

        [EditorBrowsable(EditorBrowsableState.Never)]
        public bool enableOverlapRecovery { get => true; set => Kept("enableOverlapRecovery", false); }

        /// <summary>
        /// Moves it by this much, around what's in the way. It has no gravity of its own. Returns the sides it touched.
        /// Simulated code only.
        /// </summary>
        public CollisionFlags Move(Vector3 motion) { Kept("Move"); return CollisionFlags.None; }

        /// <summary>
        /// Moves it at this speed, in units per second, with gravity. Call it once a tick. Returns whether it's on the
        /// ground. Simulated code only.
        /// </summary>
        public bool SimpleMove(Vector3 speed) { Kept("SimpleMove"); return false; }
    }

    // What the match has of a character controller, as plain C# reads it through its PurrCharacterController: the Box3D
    // package's CharacterController as the frame has it
    internal struct IdentityController
    {
        internal float SlopeLimit, StepOffset, SkinWidth, MinMoveDistance;
        internal Vector3 Velocity;
        internal CollisionFlags Flags;
        internal bool Enabled, DetectCollisions;
    }

    // ...and its Capsule, by the size it is in the world and the scale that sized it, which gives the object's, as
    // simulated code's are (Lowerer.Unity.Controller.cs, ControllerSize)
    internal struct IdentityControllerSize
    {
        internal float Radius, Height;
        internal Vector3 Center, Scale;

        internal float RadiusOfObject => Unscaled(Radius, Mathf.Max(Mathf.Abs(Scale.x), Mathf.Abs(Scale.z)));
        internal float HeightOfObject => Unscaled(Height, Mathf.Abs(Scale.y));
        internal Vector3 CenterOfObject => new Vector3(Unscaled(Center.x, Scale.x), Unscaled(Center.y, Scale.y), Unscaled(Center.z, Scale.z));

        static float Unscaled(float length, float scale) => scale == 0 ? 0 : length / scale;
    }

    internal abstract partial class IdentityHost
    {
        // The match's character controller of the object `of` (a PurrCharacterController) is on, and its capsule, where
        // that object shows an entity that has one
        internal virtual bool Controller(Component of, out IdentityController controller)
        {
            controller = default;
            return false;
        }

        internal virtual bool ControllerSize(Component of, out IdentityControllerSize size)
        {
            size = default;
            return false;
        }
    }

    public static partial class Identities
    {
        /// <summary>
        /// This character controller as it was at the start of the tick: <c>tall = target.Previous().height;</c>.
        /// Reading it doesn't wait for the methods of the tick that change it, and it can't be changed.
        /// </summary>
        public static PurrCharacterController Previous(this PurrCharacterController controller) => throw PlainCSharp.Simulated("PurrCharacterController.Previous");

        /// <summary>This character controller as it was at the start of the tick.</summary>
        public static CharacterController Previous(this CharacterController controller) => throw PlainCSharp.Simulated("CharacterController.Previous");
    }
}
#endif
