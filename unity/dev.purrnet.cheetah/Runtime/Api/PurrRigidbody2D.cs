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

        public RigidbodyType2D bodyType { get => Shown(out var b) ? TypeOf(b.Type) : m_BodyType; set => Set(ref m_BodyType, value, "bodyType"); }
        public bool simulated { get => Shown(out var b) ? !b.Paused : m_Simulated; set => Set(ref m_Simulated, value, "simulated"); }
        public float mass { get => m_Mass; set => Set(ref m_Mass, Mathf.Clamp(value, LeastMass, MostMass), "mass"); }
        public float linearDamping { get => Shown(out var b) ? b.LinearDamping : m_LinearDamping; set => Set(ref m_LinearDamping, Mathf.Max(0f, value), "linearDamping"); }
        public float angularDamping { get => Shown(out var b) ? b.AngularDamping : m_AngularDamping; set => Set(ref m_AngularDamping, Mathf.Max(0f, value), "angularDamping"); }
        public float gravityScale { get => Shown(out var b) ? b.GravityScale : m_GravityScale; set => Set(ref m_GravityScale, value, "gravityScale"); }
        public RigidbodySleepMode2D sleepMode { get => m_SleepingMode; set => Set(ref m_SleepingMode, value, "sleepMode"); }
        public CollisionDetectionMode2D collisionDetectionMode { get => m_CollisionDetection; set => Set(ref m_CollisionDetection, value, "collisionDetectionMode"); }
        public RigidbodyConstraints2D constraints { get => m_Constraints; set => Set(ref m_Constraints, value, "constraints"); }
        public bool rewind { get => Shown(out var b) ? b.Rewind : m_Rewind; set => Set(ref m_Rewind, value, "rewind"); }

        public bool freezeRotation
        {
            get => (m_Constraints & RigidbodyConstraints2D.FreezeRotation) != 0;
            set => Set(ref m_Constraints, value ? m_Constraints | RigidbodyConstraints2D.FreezeRotation : m_Constraints & ~RigidbodyConstraints2D.FreezeRotation, "freezeRotation");
        }

        // Where the match's body is and how it moves (degrees, as Unity's); of one no match has, where the object is
        // shown, and no speed
        public Vector2 position { get => Shown(out var b) ? b.Position : (Vector2)transform.position; set => Kept("position", false); }
        public float rotation { get => Shown(out var b) ? b.Angle * Degrees : transform.eulerAngles.z; set => Kept("rotation", false); }
        public Vector2 linearVelocity { get => Shown(out var b) ? b.Velocity : default; set => Kept("linearVelocity", false); }
        public float linearVelocityX { get => Shown(out var b) ? b.Velocity.x : 0f; set => Kept("linearVelocityX", false); }
        public float linearVelocityY { get => Shown(out var b) ? b.Velocity.y : 0f; set => Kept("linearVelocityY", false); }
        public float angularVelocity { get => Shown(out var b) ? b.Spin * Degrees : 0f; set => Kept("angularVelocity", false); }
        public Vector2 centerOfMass { get => default; set => Kept("centerOfMass", false); }
        public Vector2 worldCenterOfMass => transform.TransformPoint(centerOfMass);

        [Obsolete("Use PurrRigidbody2D.bodyType, as Unity's Rigidbody2D has it")]
        public bool isKinematic { get => m_BodyType == RigidbodyType2D.Kinematic; set => bodyType = value ? RigidbodyType2D.Kinematic : RigidbodyType2D.Dynamic; }
        [Obsolete("Use PurrRigidbody2D.linearVelocity, as Unity's Rigidbody2D has it")]
        public Vector2 velocity { get => linearVelocity; set => linearVelocity = value; }
        [Obsolete("Use PurrRigidbody2D.linearVelocityX, as Unity's Rigidbody2D has it")]
        public float velocityX { get => linearVelocityX; set => linearVelocityX = value; }
        [Obsolete("Use PurrRigidbody2D.linearVelocityY, as Unity's Rigidbody2D has it")]
        public float velocityY { get => linearVelocityY; set => linearVelocityY = value; }
        [Obsolete("Use PurrRigidbody2D.linearDamping, as Unity's Rigidbody2D has it")]
        public float drag { get => linearDamping; set => linearDamping = value; }
        [Obsolete("Use PurrRigidbody2D.angularDamping, as Unity's Rigidbody2D has it")]
        public float angularDrag { get => angularDamping; set => angularDamping = value; }

        // What moves a body is the match's to do, in simulated code: from plain C# each is left undone and said
        public void AddForce(Vector2 force) => Kept("AddForce");
        public void AddForce(Vector2 force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForce");
        public void AddForceX(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForceX");
        public void AddForceY(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddForceY");
        public void AddRelativeForce(Vector2 relativeForce) => Kept("AddRelativeForce");
        public void AddRelativeForce(Vector2 relativeForce, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForce");
        public void AddRelativeForceX(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForceX");
        public void AddRelativeForceY(float force, ForceMode2D mode = ForceMode2D.Force) => Kept("AddRelativeForceY");
        public void AddForceAtPosition(Vector2 force, Vector2 position) => Kept("AddForceAtPosition");
        public void AddForceAtPosition(Vector2 force, Vector2 position, ForceMode2D mode) => Kept("AddForceAtPosition");
        public void AddTorque(float torque) => Kept("AddTorque");
        public void AddTorque(float torque, ForceMode2D mode) => Kept("AddTorque");
        public void MovePosition(Vector2 position) => Kept("MovePosition");
        public void MoveRotation(float angle) => Kept("MoveRotation");
        public void MoveRotation(Quaternion rotation) => Kept("MoveRotation");
        public void MovePositionAndRotation(Vector2 position, float angle) => Kept("MovePositionAndRotation");
        public void MovePositionAndRotation(Vector2 position, Quaternion rotation) => Kept("MovePositionAndRotation");
        public void SetRotation(float angle) => Kept("SetRotation");
        public void SetRotation(Quaternion rotation) => Kept("SetRotation");
        public void Sleep() => Kept("Sleep");
        public void WakeUp() => Kept("WakeUp");

        // The body's own axes and the world's, from where the object is shown
        public Vector2 GetPoint(Vector2 point) => transform.InverseTransformPoint(point);
        public Vector2 GetRelativePoint(Vector2 relativePoint) => transform.TransformPoint(relativePoint);
        public Vector2 GetVector(Vector2 vector) => transform.InverseTransformDirection(vector);
        public Vector2 GetRelativeVector(Vector2 relativeVector) => transform.TransformDirection(relativeVector);

        // Whether the match's body is asleep
        public bool IsSleeping() => Shown(out var b) && b.Asleep;
        public bool IsAwake() => !IsSleeping();

        // What the match alone knows of the body, which simulated code asks and plain C# is handed nothing of
        public Vector2 GetPointVelocity(Vector2 point) => default;
        public Vector2 GetRelativePointVelocity(Vector2 relativePoint) => default;
        public bool IsTouching(Collider2D collider) => false;
        public bool IsTouching(Collider2D collider, ContactFilter2D contactFilter) => false;
        public bool IsTouching(ContactFilter2D contactFilter) => false;
        public bool IsTouchingLayers() => false;
        public bool IsTouchingLayers(int layerMask = -1) => false;
        public int GetContacts(Collider2D[] colliders) => 0;
        public int GetContacts(ContactFilter2D contactFilter, Collider2D[] colliders) => 0;
        public int GetContacts(ContactFilter2D contactFilter, ContactPoint2D[] contacts) => 0;
        public int GetContacts(ContactFilter2D contactFilter, List<Collider2D> colliders) => 0;
        public int GetContacts(ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => 0;
        public int GetContacts(ContactPoint2D[] contacts) => 0;
        public int GetContacts(List<Collider2D> colliders) => 0;
        public int GetContacts(List<ContactPoint2D> contacts) => 0;
        public bool OverlapPoint(Vector2 point) => false;
        public Vector2 ClosestPoint(Vector2 position) => position;
        public ColliderDistance2D Distance(Collider2D collider) => default;
        public ColliderDistance2D Distance(Vector2 thisPosition, float thisAngle, Collider2D collider, Vector2 position, float angle) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results) => 0;
        public int Cast(Vector2 direction, RaycastHit2D[] results, float distance) => 0;
        public int Cast(Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => 0;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance = float.PositiveInfinity) => 0;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;
        public int Cast(Vector2 position, float angle, Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;
        public int Cast(Vector2 position, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => 0;
        public int Overlap(List<Collider2D> results) => 0;
        public int Overlap(ContactFilter2D contactFilter, Collider2D[] results) => 0;
        public int Overlap(ContactFilter2D contactFilter, List<Collider2D> results) => 0;
        public int Overlap(Vector2 position, float angle, List<Collider2D> results) => 0;
        public int Overlap(Vector2 position, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => 0;
        [Obsolete("Use PurrRigidbody2D.Overlap, as Unity's Rigidbody2D has it")]
        public int OverlapCollider(ContactFilter2D contactFilter, Collider2D[] results) => 0;
        [Obsolete("Use PurrRigidbody2D.Overlap, as Unity's Rigidbody2D has it")]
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
