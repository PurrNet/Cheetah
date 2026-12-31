// The simulation's 2D body on a GameObject: what Unity's Rigidbody2D is to Unity's 2D physics, for the match's. An
// object with one is an entity whose body the simulation's physics moves (the Box2D package's Body, which purr unity
// bakes from this component's fields and the object's Collider2Ds), the same on every machine; Unity's own physics
// has no body for the object. Its members are Unity's Rigidbody2D's, under the same names: simulated code reaches it
// as `GetComponent<PurrRigidbody2D>()`, lowered as Unity's is (compiler/csharp/Lowering/Lowerer.Unity.Physics2D.cs).
//
// In plain C# a member reads the match's body as the frame has it, where the object shows an entity of the running
// game (IdentityHost.Body2D), and what the Inspector has and where the object is shown where not; a write while the
// match has the object is left undone and said once (PurrKept).
// purr finds it by its script's GUID (this file's .meta: unity_assets.h), and reads its fields by the names Unity's
// Rigidbody2D saves its own under, which is why they are spelled so.

#if PURR_UNITY_PHYSICS2D
using System;
using System.Collections.Generic;
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A 2D body the match's physics moves, the same on every machine. It has the members of Unity's Rigidbody2D.
    /// Unity's own physics doesn't move it. Change it in simulated code: plain C# can only read it while a match runs.
    /// </summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Rigidbody 2D")]
    public sealed class PurrRigidbody2D : MonoBehaviour
    {
        [SerializeField] RigidbodyType2D m_BodyType;
        [SerializeField] bool m_Simulated = true;
        [SerializeField] bool m_UseFullKinematicContacts;
        [SerializeField] bool m_UseAutoMass;
        [SerializeField] float m_Mass = 1f;
        [SerializeField] float m_LinearDamping;
        [SerializeField] float m_AngularDamping = 0.05f;
        [SerializeField] float m_GravityScale = 1f;
        [SerializeField] PhysicsMaterial2D m_Material;
        [SerializeField] LayerMask m_IncludeLayers;
        [SerializeField] LayerMask m_ExcludeLayers;
        [SerializeField] RigidbodyInterpolation2D m_Interpolate;
        [SerializeField] RigidbodySleepMode2D m_SleepingMode = RigidbodySleepMode2D.StartAwake;
        [SerializeField] CollisionDetectionMode2D m_CollisionDetection;
        [SerializeField] RigidbodyConstraints2D m_Constraints;
        [SerializeField] bool m_Rewind;

        // What Unity's Rigidbody2D keeps a mass and a damping to, whatever wrote them
        const float LeastMass = 0.0001f, MostMass = 1000000f;

        void OnValidate()
        {
            m_Mass = Mathf.Clamp(m_Mass, LeastMass, MostMass);
            m_LinearDamping = Mathf.Max(0f, m_LinearDamping);
            m_AngularDamping = Mathf.Max(0f, m_AngularDamping);
        }

        // The match's body of this object, where it shows an entity of the running game
        bool Shown(out IdentityBody2D body)
        {
            body = default;
            var host = IdentityHost.Current;
            return host != null && host.Body2D(this, out body);
        }

        const float Degrees = 57.2957795f;

        // Box2D.BodyType's Static, Kinematic, Dynamic as Unity's
        static RigidbodyType2D TypeOf(int type) => type == 0 ? RigidbodyType2D.Static : type == 1 ? RigidbodyType2D.Kinematic : RigidbodyType2D.Dynamic;

        // Whether the match has this object's body, which a write of `member` from plain C# leaves as it is: said once
        // a member, each game (PurrKept)
        bool Kept(string member, bool call = true) => PurrKept.Kept(this, "PurrRigidbody2D", member, call);
        void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, "PurrRigidbody2D", member, ref field, value);

        /// <summary>Whether physics moves it, only your code does, or nothing does.</summary>
        public RigidbodyType2D bodyType { get => Shown(out var b) ? TypeOf(b.Type) : m_BodyType; set => Set(ref m_BodyType, value, "bodyType"); }

        /// <summary>Whether it's in the match's physics. False takes it and its colliders out.</summary>
        public bool simulated { get => Shown(out var b) ? !b.Paused : m_Simulated; set => Set(ref m_Simulated, value, "simulated"); }

        /// <summary>Its mass in kilograms.</summary>
        public float mass { get => m_Mass; set => Set(ref m_Mass, Mathf.Clamp(value, LeastMass, MostMass), "mass"); }

        /// <summary>How quickly it slows down by itself. 0 is not at all.</summary>
        public float linearDamping { get => Shown(out var b) ? b.LinearDamping : m_LinearDamping; set => Set(ref m_LinearDamping, Mathf.Max(0f, value), "linearDamping"); }

        /// <summary>How quickly its turning slows down by itself. 0 is not at all.</summary>
        public float angularDamping { get => Shown(out var b) ? b.AngularDamping : m_AngularDamping; set => Set(ref m_AngularDamping, Mathf.Max(0f, value), "angularDamping"); }

        /// <summary>How much gravity pulls it. 1 is normal, and 0 is not at all.</summary>
        public float gravityScale { get => Shown(out var b) ? b.GravityScale : m_GravityScale; set => Set(ref m_GravityScale, value, "gravityScale"); }

        /// <summary>Whether it starts at rest, and whether it can come to rest.</summary>
        public RigidbodySleepMode2D sleepMode { get => m_SleepingMode; set => Set(ref m_SleepingMode, value, "sleepMode"); }

        /// <summary>
        /// How it's kept from passing through things when it's fast. Continuous also stops it at other moving bodies.
        /// </summary>
        public CollisionDetectionMode2D collisionDetectionMode { get => m_CollisionDetection; set => Set(ref m_CollisionDetection, value, "collisionDetectionMode"); }

        /// <summary>The axes it can't move along, and whether it can't turn.</summary>
        public RigidbodyConstraints2D constraints { get => m_Constraints; set => Set(ref m_Constraints, value, "constraints"); }

        /// <summary>
        /// Whether the match keeps where it was, so <see cref="PurrPhysics2D.Rewind(out PurrPhysicsScene2D)"/> can
        /// check a shot against what the player saw. Needs the <c>maxRewind</c> setting.
        /// </summary>
        public bool rewind { get => Shown(out var b) ? b.Rewind : m_Rewind; set => Set(ref m_Rewind, value, "rewind"); }

        /// <summary>Whether it can't turn.</summary>
        public bool freezeRotation
        {
            get => (m_Constraints & RigidbodyConstraints2D.FreezeRotation) != 0;
            set => Set(ref m_Constraints, value ? m_Constraints | RigidbodyConstraints2D.FreezeRotation : m_Constraints & ~RigidbodyConstraints2D.FreezeRotation, "freezeRotation");
        }

        // Where the match's body is and how it moves (degrees, as Unity's); of one no match has, where the object is
        // shown, and no speed
        /// <summary>Where it is in the world.</summary>
        public Vector2 position { get => Shown(out var b) ? b.Position : (Vector2)transform.position; set => Kept("position", false); }

        /// <summary>How it's turned, in degrees.</summary>
        public float rotation { get => Shown(out var b) ? b.Angle * Degrees : transform.eulerAngles.z; set => Kept("rotation", false); }

        /// <summary>How fast it moves, in units per second.</summary>
        public Vector2 linearVelocity { get => Shown(out var b) ? b.Velocity : default; set => Kept("linearVelocity", false); }

        /// <summary>How fast it moves along x, in units per second.</summary>
        public float linearVelocityX { get => Shown(out var b) ? b.Velocity.x : 0f; set => Kept("linearVelocityX", false); }

        /// <summary>How fast it moves along y, in units per second.</summary>
        public float linearVelocityY { get => Shown(out var b) ? b.Velocity.y : 0f; set => Kept("linearVelocityY", false); }

        /// <summary>How fast it turns, in degrees per second.</summary>
        public float angularVelocity { get => Shown(out var b) ? b.Spin * Degrees : 0f; set => Kept("angularVelocity", false); }

        /// <summary>Its center of mass, in the object's own space.</summary>
        public Vector2 centerOfMass { get => default; set => Kept("centerOfMass", false); }

        /// <summary>Its center of mass in the world.</summary>
        public Vector2 worldCenterOfMass => transform.TransformPoint(centerOfMass);

#if UNITY_6000_0_OR_NEWER // (the one name there is in 2022.3)
        [Obsolete("Use PurrRigidbody2D.bodyType, as Unity's Rigidbody2D has it")]
#endif
        public bool isKinematic { get => m_BodyType == RigidbodyType2D.Kinematic; set => bodyType = value ? RigidbodyType2D.Kinematic : RigidbodyType2D.Dynamic; }
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody2D.linearVelocity, as Unity's Rigidbody2D has it")]
#endif
        public Vector2 velocity { get => linearVelocity; set => linearVelocity = value; }
        [Obsolete("Use PurrRigidbody2D.linearVelocityX, as Unity's Rigidbody2D has it")]
        public float velocityX { get => linearVelocityX; set => linearVelocityX = value; }
        [Obsolete("Use PurrRigidbody2D.linearVelocityY, as Unity's Rigidbody2D has it")]
        public float velocityY { get => linearVelocityY; set => linearVelocityY = value; }
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody2D.linearDamping, as Unity's Rigidbody2D has it")]
#endif
        public float drag { get => linearDamping; set => linearDamping = value; }
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody2D.angularDamping, as Unity's Rigidbody2D has it")]
#endif
        public float angularDrag { get => angularDamping; set => angularDamping = value; }

        // What moves a body is the match's to do, in simulated code: from plain C# each is left undone and said
        /// <summary>Pushes it: with a force over the tick, or an impulse right away. Simulated code only.</summary>
        public void AddForce(Vector2 force) => Kept("AddForce");

        /// <summary>Pushes it: with a force over the tick, or an impulse right away. Simulated code only.</summary>
        public void AddForce(Vector2 force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForce");

        /// <summary>Pushes it along x. Simulated code only.</summary>
        public void AddForceX(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForceX");

        /// <summary>Pushes it along y. Simulated code only.</summary>
        public void AddForceY(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForceY");

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(Vector2 relativeForce) => Kept("AddRelativeForce");

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(Vector2 relativeForce, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForce");

        /// <summary>Pushes it along its own x. Simulated code only.</summary>
        public void AddRelativeForceX(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForceX");

        /// <summary>Pushes it along its own y. Simulated code only.</summary>
        public void AddRelativeForceY(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForceY");

        /// <summary>Pushes it at a point in the world, which can also make it turn. Simulated code only.</summary>
        public void AddForceAtPosition(Vector2 force, Vector2 position) => Kept("AddForceAtPosition");

        /// <summary>Pushes it at a point in the world, which can also make it turn. Simulated code only.</summary>
        public void AddForceAtPosition(Vector2 force, Vector2 position, ForceMode2D mode) => Kept("AddForceAtPosition");

        /// <summary>Turns it with a torque, or a turning impulse right away. Simulated code only.</summary>
        public void AddTorque(float torque) => Kept("AddTorque");

        /// <summary>Turns it with a torque, or a turning impulse right away. Simulated code only.</summary>
        public void AddTorque(float torque, ForceMode2D mode) => Kept("AddTorque");

        /// <summary>
        /// Moves it to a place over the next tick, pushing what's in the way when it's kinematic. Simulated code only.
        /// </summary>
        public void MovePosition(Vector2 position) => Kept("MovePosition");

        /// <summary>
        /// Turns it to a rotation over the next tick, in degrees or as a rotation. Simulated code only.
        /// </summary>
        public void MoveRotation(float angle) => Kept("MoveRotation");

        /// <summary>
        /// Turns it to a rotation over the next tick, in degrees or as a rotation. Simulated code only.
        /// </summary>
        public void MoveRotation(Quaternion rotation) => Kept("MoveRotation");

        /// <summary>Moves and turns it over the next tick. Simulated code only.</summary>
        public void MovePositionAndRotation(Vector2 position, float angle) => Kept("MovePositionAndRotation");

        /// <summary>Moves and turns it over the next tick. Simulated code only.</summary>
        public void MovePositionAndRotation(Vector2 position, Quaternion rotation) => Kept("MovePositionAndRotation");

        /// <summary>Turns it right away, in degrees or as a rotation. Simulated code only.</summary>
        public void SetRotation(float angle) => Kept("SetRotation");

        /// <summary>Turns it right away, in degrees or as a rotation. Simulated code only.</summary>
        public void SetRotation(Quaternion rotation) => Kept("SetRotation");

        /// <summary>Puts it to rest until something wakes it. Simulated code only.</summary>
        public void Sleep() => Kept("Sleep");

        /// <summary>Wakes it from rest. Simulated code only.</summary>
        public void WakeUp() => Kept("WakeUp");

        // The body's own axes and the world's, from where the object is shown
        /// <summary>A point in the world, given in its own space.</summary>
        public Vector2 GetPoint(Vector2 point) => transform.InverseTransformPoint(point);

        /// <summary>A point in its own space, given in the world.</summary>
        public Vector2 GetRelativePoint(Vector2 relativePoint) => transform.TransformPoint(relativePoint);

        /// <summary>A direction in the world, given in its own space.</summary>
        public Vector2 GetVector(Vector2 vector) => transform.InverseTransformDirection(vector);

        /// <summary>A direction in its own space, given in the world.</summary>
        public Vector2 GetRelativeVector(Vector2 relativeVector) => transform.TransformDirection(relativeVector);

        // Whether the match's body is asleep
        /// <summary>Whether it's at rest, so physics skips it until something wakes it.</summary>
        public bool IsSleeping() => Shown(out var b) && b.Asleep;

        /// <summary>Whether it isn't at rest.</summary>
        public bool IsAwake() => !IsSleeping();

        // What the match alone knows of the body, which simulated code asks and plain C# is handed nothing of
        /// <summary>
        /// How fast the point of it at this place in the world moves, with its turning. Simulated code only: plain C#
        /// gets zero.
        /// </summary>
        public Vector2 GetPointVelocity(Vector2 point) => default;

        /// <summary>
        /// How fast a point given in its own space moves, with its turning. Simulated code only: plain C# gets zero.
        /// </summary>
        public Vector2 GetRelativePointVelocity(Vector2 relativePoint) => default;

        /// <summary>
        /// Whether it touches a collider, or anything the filter lets through. Simulated code only: plain C# gets
        /// false.
        /// </summary>
        public bool IsTouching(Collider2D collider) => false;

        /// <summary>
        /// Whether it touches a collider, or anything the filter lets through. Simulated code only: plain C# gets
        /// false.
        /// </summary>
        public bool IsTouching(Collider2D collider, ContactFilter2D contactFilter) => false;

        /// <summary>
        /// Whether it touches a collider, or anything the filter lets through. Simulated code only: plain C# gets
        /// false.
        /// </summary>
        public bool IsTouching(ContactFilter2D contactFilter) => false;

        /// <summary>Whether it touches anything on these layers. Simulated code only: plain C# gets false.</summary>
        public bool IsTouchingLayers() => false;

        /// <summary>Whether it touches anything on these layers. Simulated code only: plain C# gets false.</summary>
        public bool IsTouchingLayers(int layerMask = -1) => false;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(Collider2D[] colliders) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(ContactFilter2D contactFilter, Collider2D[] colliders) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(ContactFilter2D contactFilter, ContactPoint2D[] contacts) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(ContactFilter2D contactFilter, List<Collider2D> colliders) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(ContactPoint2D[] contacts) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(List<Collider2D> colliders) => 0;

        /// <summary>
        /// Fills in what it touches, or where, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int GetContacts(List<ContactPoint2D> contacts) => 0;

        /// <summary>Whether one of its colliders is over a point. Simulated code only: plain C# gets false.</summary>
        public bool OverlapPoint(Vector2 point) => false;

        /// <summary>
        /// The point of its colliders nearest to a place. Simulated code only: plain C# gets the place back.
        /// </summary>
        public Vector2 ClosestPoint(Vector2 position) => position;

        /// <summary>The shortest distance between its colliders and another one. Simulated code only.</summary>
        public ColliderDistance2D Distance(Collider2D collider) => default;

        /// <summary>The shortest distance between its colliders and another one. Simulated code only.</summary>
        public ColliderDistance2D Distance(Vector2 thisPosition, float thisAngle, Collider2D collider, Vector2 position, float angle) => default;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, RaycastHit2D[] results) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, RaycastHit2D[] results, float distance) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance = float.PositiveInfinity) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 position, float angle, Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;

        /// <summary>
        /// Fills in what it would hit if it moved this way, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Cast(Vector2 position, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;

        /// <summary>
        /// Fills in the colliders it's over, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Overlap(List<Collider2D> results) => 0;

        /// <summary>
        /// Fills in the colliders it's over, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Overlap(ContactFilter2D contactFilter, Collider2D[] results) => 0;

        /// <summary>
        /// Fills in the colliders it's over, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Overlap(ContactFilter2D contactFilter, List<Collider2D> results) => 0;

        /// <summary>
        /// Fills in the colliders it's over, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Overlap(Vector2 position, float angle, List<Collider2D> results) => 0;

        /// <summary>
        /// Fills in the colliders it's over, and returns how many. Simulated code only: plain C# gets 0.
        /// </summary>
        public int Overlap(Vector2 position, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => 0;
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody2D.Overlap, as Unity's Rigidbody2D has it")]
#endif
        public int OverlapCollider(ContactFilter2D contactFilter, Collider2D[] results) => 0;
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody2D.Overlap, as Unity's Rigidbody2D has it")]
#endif
        public int OverlapCollider(ContactFilter2D contactFilter, List<Collider2D> results) => 0;

        // ---------------------------------------------------------------------------------------------------------------
        // Unity's Rigidbody2D's members the simulation's body has nothing for in code: here so that code written for
        // Unity's says why where it is simulated (PCS0533, with what to write). Those the Inspector sets are baked.

        [EditorBrowsable(EditorBrowsableState.Never)] public bool useAutoMass { get => m_UseAutoMass; set => Set(ref m_UseAutoMass, value, "useAutoMass"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool useFullKinematicContacts { get => m_UseFullKinematicContacts; set => Set(ref m_UseFullKinematicContacts, value, "useFullKinematicContacts"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public PhysicsMaterial2D sharedMaterial { get => m_Material; set => Set(ref m_Material, value, "sharedMaterial"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public LayerMask includeLayers { get => m_IncludeLayers; set => Set(ref m_IncludeLayers, value, "includeLayers"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public LayerMask excludeLayers { get => m_ExcludeLayers; set => Set(ref m_ExcludeLayers, value, "excludeLayers"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public RigidbodyInterpolation2D interpolation { get => m_Interpolate; set => Set(ref m_Interpolate, value, "interpolation"); }
        [EditorBrowsable(EditorBrowsableState.Never)] public float inertia { get => 0f; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public int attachedColliderCount => 0;
        [EditorBrowsable(EditorBrowsableState.Never)] public Vector2 totalForce { get => default; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public float totalTorque { get => 0f; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public Matrix4x4 localToWorldMatrix => transform.localToWorldMatrix;
        [EditorBrowsable(EditorBrowsableState.Never)] public int GetAttachedColliders(Collider2D[] results) => 0;
        [EditorBrowsable(EditorBrowsableState.Never)] public int GetAttachedColliders(Collider2D[] results, bool findTriggers = true) => 0;
        [EditorBrowsable(EditorBrowsableState.Never)] public int GetAttachedColliders(List<Collider2D> results) => 0;
        [EditorBrowsable(EditorBrowsableState.Never)] public int GetAttachedColliders(List<Collider2D> results, bool findTriggers = true) => 0;
    }

    public static partial class Identities
    {
        /// <summary>
        /// This body as it was at the start of the tick: <c>weight = target.Previous().mass;</c>. Reading it doesn't wait
        /// for the methods of the tick that change the body, and it can't be changed.
        /// </summary>
        public static PurrRigidbody2D Previous(this PurrRigidbody2D body) => throw PlainCSharp.Simulated("PurrRigidbody2D.Previous");
    }
}
#endif
