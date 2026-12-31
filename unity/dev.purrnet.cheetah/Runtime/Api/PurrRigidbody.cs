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
    /// <summary>
    /// A body the match's physics moves, the same on every machine. It has the members of Unity's Rigidbody. Unity's
    /// own physics doesn't move it. Change it in simulated code: plain C# can only read it while a match runs.
    /// </summary>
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

        /// <summary>How fast it moves, in units per second.</summary>
        public Vector3 linearVelocity { get => Shown(out var b) ? b.Velocity : default; set => Kept("linearVelocity", false); }

        /// <summary>How fast it turns around each axis, in radians per second.</summary>
        public Vector3 angularVelocity { get => Shown(out var b) ? b.AngularVelocity : default; set => Kept("angularVelocity", false); }

        /// <summary>Where it is in the world.</summary>
        public Vector3 position { get => Shown(out var b) ? b.Position : transform.position; set => Kept("position", false); }

        /// <summary>How it's turned in the world.</summary>
        public Quaternion rotation { get => Shown(out var b) ? b.Rotation : transform.rotation; set => Kept("rotation", false); }

        /// <summary>Whether only your code moves it. Forces, gravity and collisions then don't.</summary>
        public bool isKinematic { get => Shown(out var b) ? b.Kinematic : m_IsKinematic; set { if (!Kept("isKinematic", false)) m_IsKinematic = value; } }

        /// <summary>Whether gravity pulls it.</summary>
        public bool useGravity { get => Shown(out var b) ? b.Gravity : m_UseGravity; set { if (!Kept("useGravity", false)) m_UseGravity = value; } }

        /// <summary>How quickly it slows down by itself. 0 is not at all.</summary>
        public float linearDamping { get => Shown(out var b) ? b.LinearDamping : m_LinearDamping; set { if (!Kept("linearDamping", false)) m_LinearDamping = Mathf.Max(0f, value); } }

        /// <summary>How quickly its turning slows down by itself. 0 is not at all.</summary>
        public float angularDamping { get => Shown(out var b) ? b.AngularDamping : m_AngularDamping; set { if (!Kept("angularDamping", false)) m_AngularDamping = Mathf.Max(0f, value); } }

        /// <summary>Its mass in kilograms.</summary>
        public float mass { get => Shown(out var b) ? b.Mass : m_Mass; set { if (!Kept("mass", false)) m_Mass = Mathf.Clamp(value, LeastMass, MostMass); } }

        /// <summary>Whether its colliders decide its center of mass.</summary>
        public bool automaticCenterOfMass { get => Shown(out var b) ? b.AutomaticCenterOfMass : m_ImplicitCom; set { if (!Kept("automaticCenterOfMass", false)) m_ImplicitCom = value; } }

        // Where code or the Inspector set it; the one the colliders make, which only the match works out, reads zero
        /// <summary>
        /// Its center of mass, in the object's own space. Setting it turns <c>automaticCenterOfMass</c> off.
        /// </summary>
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

        /// <summary>
        /// The fastest it spins, in radians per second: its own, where simulated code set one, or else the project's. As
        /// Unity's, it isn't in the Inspector.
        /// </summary>
        public float maxAngularVelocity
        {
            get => Shown(out var b) ? (b.MaxAngularVelocity >= 0 ? b.MaxAngularVelocity : Physics.defaultMaxAngularSpeed) : ownTopSpin ?? Physics.defaultMaxAngularSpeed;
            set { if (!Kept("maxAngularVelocity", false)) ownTopSpin = Mathf.Abs(value); }
        }
        float? ownTopSpin;

        /// <summary>Its center of mass in the world.</summary>
        public Vector3 worldCenterOfMass => transform.TransformPoint(centerOfMass);

        /// <summary>
        /// How it's kept from passing through things when it's fast. Continuous Dynamic also stops it at other moving
        /// bodies.
        /// </summary>
        public CollisionDetectionMode collisionDetectionMode { get => m_CollisionDetection; set { if (!Kept("collisionDetectionMode", false)) m_CollisionDetection = value; } }

        /// <summary>The axes it can't move along or turn around.</summary>
        public RigidbodyConstraints constraints { get => m_Constraints; set { if (!Kept("constraints", false)) m_Constraints = value; } }

        /// <summary>
        /// Whether the match keeps where it was, so <see cref="PurrPhysics.Rewind(out PurrPhysicsScene)"/> can check a
        /// shot against what the player saw. Needs the <c>maxRewind</c> setting.
        /// </summary>
        public bool rewind { get => Shown(out var b) ? b.Rewind : m_Rewind; set { if (!Kept("rewind", false)) m_Rewind = value; } }

        /// <summary>Whether it can't turn at all.</summary>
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

        /// <summary>Whether it's at rest, so physics skips it until something wakes it.</summary>
        public bool IsSleeping() => Shown(out var b) && b.Asleep;

        /// <summary>Lets its colliders decide its center of mass again.</summary>
        public void ResetCenterOfMass() { if (!Kept("ResetCenterOfMass", true)) m_ImplicitCom = true; }

        // What moves a body is the match's to do, in simulated code: from plain C# each is left undone and said
        /// <summary>
        /// Pushes it. <see cref="ForceMode"/> says how: a force over the tick, or a change right away, with its mass or
        /// without. Simulated code only.
        /// </summary>
        public void AddForce(Vector3 force) => Kept("AddForce", true);

        /// <summary>
        /// Pushes it. <see cref="ForceMode"/> says how: a force over the tick, or a change right away, with its mass or
        /// without. Simulated code only.
        /// </summary>
        public void AddForce(Vector3 force, ForceMode mode) => Kept("AddForce", true);

        /// <summary>
        /// Pushes it. <see cref="ForceMode"/> says how: a force over the tick, or a change right away, with its mass or
        /// without. Simulated code only.
        /// </summary>
        public void AddForce(float x, float y, float z) => Kept("AddForce", true);

        /// <summary>
        /// Pushes it. <see cref="ForceMode"/> says how: a force over the tick, or a change right away, with its mass or
        /// without. Simulated code only.
        /// </summary>
        public void AddForce(float x, float y, float z, ForceMode mode) => Kept("AddForce", true);

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(Vector3 force) => Kept("AddRelativeForce", true);

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(Vector3 force, ForceMode mode) => Kept("AddRelativeForce", true);

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(float x, float y, float z) => Kept("AddRelativeForce", true);

        /// <summary>Pushes it along its own axes. Simulated code only.</summary>
        public void AddRelativeForce(float x, float y, float z, ForceMode mode) => Kept("AddRelativeForce", true);

        /// <summary>Turns it with a torque around the world's axes. Simulated code only.</summary>
        public void AddTorque(Vector3 torque) => Kept("AddTorque", true);

        /// <summary>Turns it with a torque around the world's axes. Simulated code only.</summary>
        public void AddTorque(Vector3 torque, ForceMode mode) => Kept("AddTorque", true);

        /// <summary>Turns it with a torque around the world's axes. Simulated code only.</summary>
        public void AddTorque(float x, float y, float z) => Kept("AddTorque", true);

        /// <summary>Turns it with a torque around the world's axes. Simulated code only.</summary>
        public void AddTorque(float x, float y, float z, ForceMode mode) => Kept("AddTorque", true);

        /// <summary>Turns it with a torque around its own axes. Simulated code only.</summary>
        public void AddRelativeTorque(Vector3 torque) => Kept("AddRelativeTorque", true);

        /// <summary>Turns it with a torque around its own axes. Simulated code only.</summary>
        public void AddRelativeTorque(Vector3 torque, ForceMode mode) => Kept("AddRelativeTorque", true);

        /// <summary>Turns it with a torque around its own axes. Simulated code only.</summary>
        public void AddRelativeTorque(float x, float y, float z) => Kept("AddRelativeTorque", true);

        /// <summary>Turns it with a torque around its own axes. Simulated code only.</summary>
        public void AddRelativeTorque(float x, float y, float z, ForceMode mode) => Kept("AddRelativeTorque", true);

        /// <summary>Pushes it at a point in the world, which can also make it turn. Simulated code only.</summary>
        public void AddForceAtPosition(Vector3 force, Vector3 position) => Kept("AddForceAtPosition", true);

        /// <summary>Pushes it at a point in the world, which can also make it turn. Simulated code only.</summary>
        public void AddForceAtPosition(Vector3 force, Vector3 position, ForceMode mode) => Kept("AddForceAtPosition", true);

        /// <summary>
        /// Pushes it away from an explosion, less the farther it is. 0 for the radius is the same push at any distance.
        /// Simulated code only.
        /// </summary>
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius) => Kept("AddExplosionForce", true);

        /// <summary>
        /// Pushes it away from an explosion, less the farther it is. 0 for the radius is the same push at any distance.
        /// Simulated code only.
        /// </summary>
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier) => Kept("AddExplosionForce", true);

        /// <summary>
        /// Pushes it away from an explosion, less the farther it is. 0 for the radius is the same push at any distance.
        /// Simulated code only.
        /// </summary>
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier, ForceMode mode) => Kept("AddExplosionForce", true);

        /// <summary>
        /// Moves it to a place over the next tick, pushing what's in the way when it's kinematic. Simulated code only.
        /// </summary>
        public void MovePosition(Vector3 position) => Kept("MovePosition", true);

        /// <summary>Turns it to a rotation over the next tick. Simulated code only.</summary>
        public void MoveRotation(Quaternion rotation) => Kept("MoveRotation", true);

        /// <summary>Moves and turns it over the next tick. Simulated code only.</summary>
        public void Move(Vector3 position, Quaternion rotation) => Kept("Move", true);

        /// <summary>Puts it to rest until something wakes it. Simulated code only.</summary>
        public void Sleep() => Kept("Sleep", true);

        /// <summary>Wakes it from rest. Simulated code only.</summary>
        public void WakeUp() => Kept("WakeUp", true);

        // What a point of the body does, from the frame's velocities (plain C#; simulated code's is lowered)
        /// <summary>How fast the point of it at this place in the world moves, with its turning.</summary>
        public Vector3 GetPointVelocity(Vector3 worldPoint) =>
            Shown(out var b) ? b.Velocity + Vector3.Cross(b.AngularVelocity, worldPoint - transform.TransformPoint(b.AutomaticCenterOfMass ? default : b.CenterOfMass)) : default;

        /// <summary>How fast a point given in its own space moves, with its turning.</summary>
        public Vector3 GetRelativePointVelocity(Vector3 relativePoint) => GetPointVelocity(transform.TransformPoint(relativePoint));

        // The point nearest `position` on the boxes around this object's colliders, as Unity has them this frame: the
        // nearest of each collider's own (plain C#; simulated code's is lowered, from the box around the match's shapes).
        // A collider under another PurrRigidbody below this one is that body's
        /// <summary>The point of its colliders' bounds nearest to a place in the world.</summary>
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
        /// <summary>
        /// Whether it would hit something if it moved this way. Simulated code only: plain C# always gets false.
        /// </summary>
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return false; }

        /// <summary>
        /// Whether it would hit something if it moved this way. Simulated code only: plain C# always gets false.
        /// </summary>
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return false; }

        /// <summary>
        /// Whether it would hit something if it moved this way. Simulated code only: plain C# always gets false.
        /// </summary>
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return false; }

        /// <summary>
        /// Everything it would hit if it moved this way. Simulated code only: plain C# gets an empty array.
        /// </summary>
        public RaycastHit[] SweepTestAll(Vector3 direction) => Array.Empty<RaycastHit>();

        /// <summary>
        /// Everything it would hit if it moved this way. Simulated code only: plain C# gets an empty array.
        /// </summary>
        public RaycastHit[] SweepTestAll(Vector3 direction, float maxDistance) => Array.Empty<RaycastHit>();

        /// <summary>
        /// Everything it would hit if it moved this way. Simulated code only: plain C# gets an empty array.
        /// </summary>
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
