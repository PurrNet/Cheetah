// The simulation's body on a GameObject: what Unity's Rigidbody is to Unity's physics, for the match's. An object with
// one is an entity whose body the simulation's physics moves (the Box3D package's Body, which purr unity bakes from
// this component's fields and the object's colliders), the same on every machine; Unity's own physics has no body for
// the object and never moves it. Its members are Unity's Rigidbody's, under the same names: simulated code reaches it
// as `GetComponent<PurrRigidbody>()`, lowered as Unity's is (compiler/csharp/Lowering/Lowerer.Unity.Physics.cs). Plain
// C# reads the match's body through it as the frame has it; what it writes while the match has the body changes
// nothing of the match and is said once a member, and outside a match sets what the Inspector shows.
//
// purr finds it by its script's GUID (this file's .meta: PURR_RIGIDBODY_GUID in compiler/cli/unity_assets.h), and reads
// its fields by the names Unity's Rigidbody saves its own under, which is why they are spelled so.

#if PURR_UNITY_PHYSICS
using System;
using System.ComponentModel;
using UnityEngine;

namespace PurrNet.Cheetah
{
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Rigidbody")]
    public sealed class PurrRigidbody : MonoBehaviour
    {
        [SerializeField] float m_Mass = 1f;
        [SerializeField] float m_LinearDamping;
        [SerializeField] float m_AngularDamping = 0.05f;
        [SerializeField] bool m_ImplicitCom = true;
        [SerializeField] Vector3 m_CenterOfMass;
        [SerializeField] bool m_UseGravity = true;
        [SerializeField] bool m_IsKinematic;
        [SerializeField] CollisionDetectionMode m_CollisionDetection;
        [SerializeField] RigidbodyConstraints m_Constraints;
        [SerializeField] bool m_Rewind;

        // What Unity's Rigidbody keeps a mass and a damping to, whatever wrote them (the Inspector, a preset, a script)
        const float LeastMass = 1e-7f, MostMass = 1e9f;

        void OnValidate()
        {
            m_Mass = Mathf.Clamp(m_Mass, LeastMass, MostMass);
            m_LinearDamping = Mathf.Max(0f, m_LinearDamping);
            m_AngularDamping = Mathf.Max(0f, m_AngularDamping);
        }

        // The match's body of this object, where it shows an entity of the running game
        bool Shown(out IdentityBody body)
        {
            body = default;
            var host = IdentityHost.Current;
            return host != null && host.Body(this, out body);
        }

        // Whether the match has this object's body, which a write of `member` from plain C# leaves as it is: said once
        // a member, each game (PurrKept)
        bool Kept(string member, bool call) => PurrKept.Kept(this, "PurrRigidbody", member, call);

        public Vector3 linearVelocity { get => Shown(out var b) ? b.Velocity : default; set => Kept("linearVelocity", false); }
        public Vector3 angularVelocity { get => Shown(out var b) ? b.AngularVelocity : default; set => Kept("angularVelocity", false); }
        public Vector3 position { get => Shown(out var b) ? b.Position : transform.position; set => Kept("position", false); }
        public Quaternion rotation { get => Shown(out var b) ? b.Rotation : transform.rotation; set => Kept("rotation", false); }
        public bool isKinematic { get => Shown(out var b) ? b.Kinematic : m_IsKinematic; set { if (!Kept("isKinematic", false)) m_IsKinematic = value; } }
        public bool useGravity { get => Shown(out var b) ? b.Gravity : m_UseGravity; set { if (!Kept("useGravity", false)) m_UseGravity = value; } }
        public float linearDamping { get => Shown(out var b) ? b.LinearDamping : m_LinearDamping; set { if (!Kept("linearDamping", false)) m_LinearDamping = Mathf.Max(0f, value); } }
        public float angularDamping { get => Shown(out var b) ? b.AngularDamping : m_AngularDamping; set { if (!Kept("angularDamping", false)) m_AngularDamping = Mathf.Max(0f, value); } }
        public float mass { get => Shown(out var b) ? b.Mass : m_Mass; set { if (!Kept("mass", false)) m_Mass = Mathf.Clamp(value, LeastMass, MostMass); } }
        public bool automaticCenterOfMass { get => Shown(out var b) ? b.AutomaticCenterOfMass : m_ImplicitCom; set { if (!Kept("automaticCenterOfMass", false)) m_ImplicitCom = value; } }

        // Where code or the Inspector set it; the one the colliders make, which only the match works out, reads zero
        public Vector3 centerOfMass
        {
            get => Shown(out var b) ? (b.AutomaticCenterOfMass ? default : b.CenterOfMass) : m_ImplicitCom ? default : m_CenterOfMass;
            set
            {
                if (Kept("centerOfMass", false)) return;
                m_CenterOfMass = value;
                m_ImplicitCom = false;
            }
        }

        // Its own, where simulated code set one, or else the project's. As Unity's, it isn't in the Inspector
        public float maxAngularVelocity
        {
            get => Shown(out var b) ? (b.MaxAngularVelocity >= 0 ? b.MaxAngularVelocity : Physics.defaultMaxAngularSpeed) : ownTopSpin ?? Physics.defaultMaxAngularSpeed;
            set { if (!Kept("maxAngularVelocity", false)) ownTopSpin = Mathf.Abs(value); }
        }
        float? ownTopSpin;

        public Vector3 worldCenterOfMass => transform.TransformPoint(centerOfMass);
        public CollisionDetectionMode collisionDetectionMode { get => m_CollisionDetection; set { if (!Kept("collisionDetectionMode", false)) m_CollisionDetection = value; } }
        public RigidbodyConstraints constraints { get => m_Constraints; set { if (!Kept("constraints", false)) m_Constraints = value; } }
        public bool rewind { get => Shown(out var b) ? b.Rewind : m_Rewind; set { if (!Kept("rewind", false)) m_Rewind = value; } }

        public bool freezeRotation
        {
            get => (m_Constraints & RigidbodyConstraints.FreezeRotation) == RigidbodyConstraints.FreezeRotation;
            set
            {
                if (Kept("freezeRotation", false)) return;
                m_Constraints = value ? m_Constraints | RigidbodyConstraints.FreezeRotation : m_Constraints & ~RigidbodyConstraints.FreezeRotation;
            }
        }

#if UNITY_6000_0_OR_NEWER // (the one name there is in 2022.3)
        [Obsolete("Use PurrRigidbody.linearVelocity, as Unity's Rigidbody has it")]
#endif
        public Vector3 velocity { get => linearVelocity; set => linearVelocity = value; }
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody.linearDamping, as Unity's Rigidbody has it")]
#endif
        public float drag { get => linearDamping; set => linearDamping = value; }
#if UNITY_6000_0_OR_NEWER
        [Obsolete("Use PurrRigidbody.angularDamping, as Unity's Rigidbody has it")]
#endif
        public float angularDrag { get => angularDamping; set => angularDamping = value; }

        public bool IsSleeping() => Shown(out var b) && b.Asleep;
        public void ResetCenterOfMass() { if (!Kept("ResetCenterOfMass", true)) m_ImplicitCom = true; }

        // What moves a body is the match's to do, in simulated code: from plain C# each is left undone and said
        public void AddForce(Vector3 force) => Kept("AddForce", true);
        public void AddForce(Vector3 force, ForceMode mode) => Kept("AddForce", true);
        public void AddForce(float x, float y, float z) => Kept("AddForce", true);
        public void AddForce(float x, float y, float z, ForceMode mode) => Kept("AddForce", true);
        public void AddRelativeForce(Vector3 force) => Kept("AddRelativeForce", true);
        public void AddRelativeForce(Vector3 force, ForceMode mode) => Kept("AddRelativeForce", true);
        public void AddRelativeForce(float x, float y, float z) => Kept("AddRelativeForce", true);
        public void AddRelativeForce(float x, float y, float z, ForceMode mode) => Kept("AddRelativeForce", true);
        public void AddTorque(Vector3 torque) => Kept("AddTorque", true);
        public void AddTorque(Vector3 torque, ForceMode mode) => Kept("AddTorque", true);
        public void AddTorque(float x, float y, float z) => Kept("AddTorque", true);
        public void AddTorque(float x, float y, float z, ForceMode mode) => Kept("AddTorque", true);
        public void AddRelativeTorque(Vector3 torque) => Kept("AddRelativeTorque", true);
        public void AddRelativeTorque(Vector3 torque, ForceMode mode) => Kept("AddRelativeTorque", true);
        public void AddRelativeTorque(float x, float y, float z) => Kept("AddRelativeTorque", true);
        public void AddRelativeTorque(float x, float y, float z, ForceMode mode) => Kept("AddRelativeTorque", true);
        public void AddForceAtPosition(Vector3 force, Vector3 position) => Kept("AddForceAtPosition", true);
        public void AddForceAtPosition(Vector3 force, Vector3 position, ForceMode mode) => Kept("AddForceAtPosition", true);
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius) => Kept("AddExplosionForce", true);
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier) => Kept("AddExplosionForce", true);
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier, ForceMode mode) => Kept("AddExplosionForce", true);
        public void MovePosition(Vector3 position) => Kept("MovePosition", true);
        public void MoveRotation(Quaternion rotation) => Kept("MoveRotation", true);
        public void Move(Vector3 position, Quaternion rotation) => Kept("Move", true);
        public void Sleep() => Kept("Sleep", true);
        public void WakeUp() => Kept("WakeUp", true);

        // What a point of the body does, from the frame's velocities (plain C#; simulated code's is lowered)
        public Vector3 GetPointVelocity(Vector3 worldPoint) =>
            Shown(out var b) ? b.Velocity + Vector3.Cross(b.AngularVelocity, worldPoint - transform.TransformPoint(b.AutomaticCenterOfMass ? default : b.CenterOfMass)) : default;
        public Vector3 GetRelativePointVelocity(Vector3 relativePoint) => GetPointVelocity(transform.TransformPoint(relativePoint));

        // The point nearest `position` on the boxes around this object's colliders, as Unity has them this frame: the
        // nearest of each collider's own (plain C#; simulated code's is lowered, from the box around the match's shapes).
        // A collider under another PurrRigidbody below this one is that body's
        public Vector3 ClosestPointOnBounds(Vector3 position)
        {
            var nearest = position;
            var best = float.PositiveInfinity;
            foreach (var shape in GetComponentsInChildren<Collider>())
            {
                if (!shape.enabled || shape.GetComponentInParent<PurrRigidbody>() != this) continue;
                var point = shape.ClosestPointOnBounds(position);
                var away = (point - position).sqrMagnitude;
                if (away >= best) continue;
                best = away;
                nearest = point;
            }
            return nearest;
        }

        // What the body would meet moved along a direction, which only simulated code asks: the shapes are the match's, so
        // plain C# meets nothing (as PurrRigidbody2D.Cast)
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return false; }
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return false; }
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return false; }
        public RaycastHit[] SweepTestAll(Vector3 direction) => Array.Empty<RaycastHit>();
        public RaycastHit[] SweepTestAll(Vector3 direction, float maxDistance) => Array.Empty<RaycastHit>();
        public RaycastHit[] SweepTestAll(Vector3 direction, float maxDistance, QueryTriggerInteraction queryTriggerInteraction) => Array.Empty<RaycastHit>();

        // ---------------------------------------------------------------------------------------------------------------
        // Unity's Rigidbody's members the simulation's body has nothing for: here so that code written for Unity's says
        // why where it is simulated (PCS0533, with what to write), and in plain C# reads Unity's default and sets nothing.

        [EditorBrowsable(EditorBrowsableState.Never)] public Vector3 inertiaTensor { get => Vector3.one; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public Quaternion inertiaTensorRotation { get => Quaternion.identity; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool automaticInertiaTensor { get => true; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public void ResetInertiaTensor() { }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool detectCollisions { get => true; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public LayerMask includeLayers { get => default; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public LayerMask excludeLayers { get => default; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public RigidbodyInterpolation interpolation { get => RigidbodyInterpolation.None; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public float maxLinearVelocity { get => float.PositiveInfinity; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public float maxDepenetrationVelocity { get => float.PositiveInfinity; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public float sleepThreshold { get => 0; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public int solverIterations { get => 0; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public int solverVelocityIterations { get => 0; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public Vector3 GetAccumulatedForce() => default;
        [EditorBrowsable(EditorBrowsableState.Never)] public Vector3 GetAccumulatedTorque() => default;
        [EditorBrowsable(EditorBrowsableState.Never)] public void PublishTransform() { }
    }

    public static partial class Identities
    {
        /// <summary>
        /// This body as it was at the start of the tick: <c>weight = target.Previous().mass;</c>. Reading it doesn't wait
        /// for the methods of the tick that change the body, and it can't be changed.
        /// </summary>
        public static PurrRigidbody Previous(this PurrRigidbody body) => throw PlainCSharp.Simulated("PurrRigidbody.Previous");
    }
}
#endif
