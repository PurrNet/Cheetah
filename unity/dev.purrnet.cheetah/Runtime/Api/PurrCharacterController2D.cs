// A character that runs along 2D ground: beside a Kinematic PurrRigidbody2D, simulated code calls `SimpleMove` each tick and
// the match runs it over slopes, up walls and around loops (the Box2D package's CharacterController, which purr unity bakes
// from this component's fields: compiler/cli/unity_physics2d.inc). Its shape is the object's own Collider2Ds. Simulated code
// reaches it as `GetComponent<PurrCharacterController2D>()` or through a field the Inspector fills, lowered to that component
// (compiler/csharp/Lowering/Lowerer.Unity.Agents.cs). Plain C# reads the match's through it as the frame has it; what it
// writes while the match has the character changes nothing of the match and is said once a member, and outside a match sets
// what the Inspector shows.
//
// purr finds it by its script's GUID (this file's .meta: PURR_CHARACTER_CONTROLLER_2D_GUID in compiler/cli/unity_assets.h),
// and reads its fields by the names here.

#if PURR_UNITY_PHYSICS2D
using System;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>Runs a character along 2D ground: over slopes, up walls and around loops. Put it beside a Kinematic PurrRigidbody2D.</summary>
    [DisallowMultipleComponent]
    [RequireComponent(typeof(PurrRigidbody2D))]
    [AddComponentMenu("PurrNet Cheetah/Purr Character Controller 2D")]
    public sealed class PurrCharacterController2D : MonoBehaviour
    {
        [Tooltip("The steepest ground it stands on, and the sharpest corner it runs over, in degrees.")]
        [SerializeField, Range(0, 89)] float m_SlopeLimit = 45f;
        [Tooltip("How fast it has to run to stay on ground steeper than Slope Limit, like a wall or a loop, in meters per second.")]
        [SerializeField, Min(0)] float m_StickSpeed = 5f;
        [Tooltip("How much gravity pulls it in the air. 1 is the project's gravity.")]
        [SerializeField] float m_GravityScale = 1f;
        [Tooltip("The layers it walks on and is stopped by.")]
        [SerializeField] LayerMask m_LayerMask = -1;

        // The match's controller of this object, where the object shows an entity of the running game
        bool Shown(out IdentityController2D controller)
        {
            controller = default;
            var host = IdentityHost.Current;
            return host != null && host.Controller2D(this, out controller);
        }

        bool Kept(string member, bool call = false) => PurrKept.Kept(this, "PurrCharacterController2D", member, call);
        void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, "PurrCharacterController2D", member, ref field, value);

        /// <summary>The steepest ground it stands on, and the sharpest corner it runs over, in degrees.</summary>
        public float slopeLimit { get => Shown(out var c) ? c.SlopeLimit : m_SlopeLimit; set => Set(ref m_SlopeLimit, value, "slopeLimit"); }
        /// <summary>How fast it has to run to stay on ground steeper than <see cref="slopeLimit"/>, in meters per second.</summary>
        public float stickSpeed { get => Shown(out var c) ? c.StickSpeed : m_StickSpeed; set => Set(ref m_StickSpeed, value, "stickSpeed"); }
        /// <summary>How much gravity pulls it in the air. 1 is the project's gravity.</summary>
        public float gravityScale { get => Shown(out var c) ? c.GravityScale : m_GravityScale; set => Set(ref m_GravityScale, value, "gravityScale"); }
        /// <summary>The layers it walks on and is stopped by.</summary>
        public LayerMask layerMask { get => Shown(out var c) ? c.LayerMask : m_LayerMask; set => Set(ref m_LayerMask, value, "layerMask"); }

        /// <summary>How it moves, in meters per second. Add <c>groundNormal * jump</c> to it to jump.</summary>
        public Vector2 velocity { get => Shown(out var c) ? c.Velocity : default; set => Kept("velocity"); }
        /// <summary>Whether it stands on the ground.</summary>
        public bool isGrounded => Shown(out var c) && c.Grounded;
        /// <summary>The way out of the ground it's on. In the air it's up.</summary>
        public Vector2 groundNormal => Shown(out var c) ? c.GroundNormal : Vector2.up;
        /// <summary>How fast it goes along the ground, in meters per second. Below zero it goes left.</summary>
        public float groundSpeed => Shown(out var c) ? c.GroundSpeed : 0;

        /// <summary>Runs it along the ground in this tick, in meters per second. Below zero it goes left. Gravity is applied for you.</summary>
        public void SimpleMove(float speed) => Kept("SimpleMove", true);
    }

    // What the match has of a character, as plain C# reads it through its PurrCharacterController2D: the Box2D package's
    // CharacterController as the frame has it
    internal struct IdentityController2D
    {
        internal float SlopeLimit, StickSpeed, GravityScale, GroundSpeed;
        internal int LayerMask;
        internal Vector2 Velocity, GroundNormal;
        internal bool Grounded;
    }

    internal abstract partial class IdentityHost
    {
        // The match's controller of the object `of` (a PurrCharacterController2D) is on, where that object shows an entity
        // that has one
        internal virtual bool Controller2D(Component of, out IdentityController2D controller)
        {
            controller = default;
            return false;
        }
    }

    public static partial class Identities
    {
        /// <summary>
        /// This character as it was at the start of the tick: <c>speed = target.Previous().groundSpeed;</c>. Reading it
        /// doesn't wait for the methods of the tick that change it, and it can't be changed.
        /// </summary>
        public static PurrCharacterController2D Previous(this PurrCharacterController2D controller) => throw PlainCSharp.Simulated("PurrCharacterController2D.Previous");
    }
}
#endif
