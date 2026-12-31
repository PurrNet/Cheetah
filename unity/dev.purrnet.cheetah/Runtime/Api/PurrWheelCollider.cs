// The simulation's wheel on a GameObject: what Unity's WheelCollider is to Unity's physics, for the match's. An object
// with one, on a PurrRigidbody's object or under it, is a wheel of that body (the Box3D package's Wheel, which purr
// unity bakes from this component's fields: compiler/cli/unity_physics.inc), the same on every machine. Its members are
// Unity's WheelCollider's, under the same names: simulated code reaches it as `GetComponent<PurrWheelCollider>()` or
// through a field the Inspector fills, lowered as Unity's is (compiler/csharp/Lowering/Lowerer.Unity.Physics.Wheels.cs).
// Plain C# reads the match's wheel through it as the frame has it; what it writes while the match has the wheel changes
// nothing of the match and is said once a member, and outside a match sets what the Inspector shows.
//
// One member is the package's own: the Wheel Mesh, which this machine moves as the wheel is each frame (its suspension,
// its steering, its turning), with no code (Runtime/CSharp/PurrWheelsShown.cs).
//
// purr finds it by its script's GUID (this file's .meta: PURR_WHEEL_COLLIDER_GUID in compiler/cli/unity_assets.h), and
// reads its fields by the names Unity's WheelCollider saves its own under, which is why they are spelled so.

#if PURR_UNITY_PHYSICS && PURR_UNITY_VEHICLES
using System;
using System.Collections.Generic;
using System.ComponentModel;
using UnityEngine;
using Component = UnityEngine.Component;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A wheel of the <see cref="PurrRigidbody"/> on this object or above it, the same on every machine. It has the
    /// members of Unity's WheelCollider. Drive it in simulated code: plain C# can only read it while a match runs.
    /// </summary>
    [DisallowMultipleComponent]
    [AddComponentMenu("PurrNet Cheetah/Purr Wheel Collider")]
    public sealed class PurrWheelCollider : MonoBehaviour
    {
        // As Unity saves its own, which its structs for them aren't saved as
        [Serializable] struct Spring { public float spring, damper, targetPosition; }
        [Serializable] struct Friction { public float m_ExtremumSlip, m_ExtremumValue, m_AsymptoteSlip, m_AsymptoteValue, m_Stiffness; }

        [SerializeField] float m_Mass = 20f;
        [SerializeField] float m_Radius = 0.5f;
        [SerializeField] float m_WheelDampingRate = 0.25f;
        [SerializeField] float m_SuspensionDistance = 0.3f;
        [SerializeField] float m_ForceAppPointDistance;
        [SerializeField] Vector3 m_Center;
        [SerializeField] Spring m_SuspensionSpring = new Spring { spring = 35000f, damper = 4500f, targetPosition = 0.5f };
        [SerializeField] Friction m_ForwardFriction = new Friction { m_ExtremumSlip = 0.4f, m_ExtremumValue = 1f, m_AsymptoteSlip = 0.8f, m_AsymptoteValue = 0.5f, m_Stiffness = 1f };
        [SerializeField] Friction m_SidewaysFriction = new Friction { m_ExtremumSlip = 0.2f, m_ExtremumValue = 1f, m_AsymptoteSlip = 0.5f, m_AsymptoteValue = 0.75f, m_Stiffness = 1f };
        [SerializeField] LayerMask m_ExcludeLayers;
        [SerializeField] Transform m_WheelMesh;

        // What Unity's WheelCollider holds a mass and a damping to, whatever wrote them
        const float LeastMass = 1e-5f, LeastDamping = 1e-3f;

        // The wheels that have a mesh to show, which the runner moves each frame (PurrWheelsShown), and what it
        // keeps of each: its PurrEntity and its mesh's, how its mesh was turned on the body before the first move, and
        // where it last put the mesh and Unity then had it, both in the world
        internal static readonly List<PurrWheelCollider> Meshed = new List<PurrWheelCollider>();
        [NonSerialized] internal Component Entity, MeshEntity;
        [NonSerialized] internal int MeshAt; // PurrIdentities.Binds as the mesh was last asked for a PurrEntity
        [NonSerialized] internal Transform Placed; // The mesh `Turn` and what follows are of
        [NonSerialized] internal Quaternion Turn, Put, Had;
        [NonSerialized] internal Vector3 PutAt, HadAt;
        [NonSerialized] internal Quaternion LeftAs; // How the mesh was turned on what holds it as it was last left
        [NonSerialized] PurrRigidbody body;
        [NonSerialized] bool awake;
        [NonSerialized] bool matched;
        [NonSerialized] int matchAt;
        [NonSerialized] IdentityWheel match;

        /// <summary>Told as a wheel's mesh is no longer moved for it: the wheel is gone, or has another.</summary>
        internal static Action<PurrWheelCollider> OnLeft;

        // (a wheel that is off still has its place, which its mesh is shown at)
        void Awake()
        {
            awake = true;
            Follow();
        }

        void OnDestroy() => Leave();
        void OnEnable() { } // A script with one has its checkbox in the Inspector, which the bake reads
        void OnDisable() => body = null; // An object that is off isn't told that it was put under another

        // Whether the mesh can be moved as the wheel is: an object of its own in a scene. Moving the wheel's own object, or
        // one above it, would move the wheel; and one that is a file is every wheel's
        internal static string WhyNotMoved(PurrWheelCollider wheel, Transform mesh)
        {
            if (mesh == null) return null;
            if (wheel.transform.IsChildOf(mesh))
                return $"{mesh.name} is the wheel's own object or one above it, so moving it would move the wheel. Use an object of its own, beside the wheel's under the PurrRigidbody";
            if (wheel.gameObject.scene.IsValid() && !mesh.gameObject.scene.IsValid())
                return $"{mesh.name} is a prefab or a model file, not an object in the scene. Put it under the PurrRigidbody, and use that object";
            return null;
        }

        void Follow()
        {
            if (m_WheelMesh != null && WhyNotMoved(this, m_WheelMesh) == null) Meshed.Add(this);
        }

        void Leave()
        {
            if (Meshed.Remove(this)) OnLeft?.Invoke(this);
        }

        void OnValidate()
        {
            m_Mass = Mathf.Max(LeastMass, m_Mass);
            m_Radius = Mathf.Max(0f, m_Radius);
            m_WheelDampingRate = Mathf.Max(LeastDamping, m_WheelDampingRate);
            m_SuspensionDistance = Mathf.Max(0f, m_SuspensionDistance);
            m_SuspensionSpring = Held(m_SuspensionSpring);
            m_ForwardFriction.m_ExtremumSlip = Mathf.Max(0f, m_ForwardFriction.m_ExtremumSlip);
            m_SidewaysFriction.m_ExtremumSlip = Mathf.Max(0f, m_SidewaysFriction.m_ExtremumSlip);
            // Another Wheel Mesh given in the Inspector as the game runs
            if (!Application.isPlaying || !awake) return;
            Leave();
            Follow();
        }

        static Spring Held(Spring s) => new Spring { spring = Mathf.Max(0f, s.spring), damper = Mathf.Max(0f, s.damper), targetPosition = Mathf.Clamp01(s.targetPosition) };

        static WheelFrictionCurve Of(Friction f) => new WheelFrictionCurve
        {
            extremumSlip = f.m_ExtremumSlip, extremumValue = f.m_ExtremumValue, asymptoteSlip = f.m_AsymptoteSlip, asymptoteValue = f.m_AsymptoteValue, stiffness = f.m_Stiffness,
        };

        static Friction Of(WheelFrictionCurve f) => new Friction
        {
            m_ExtremumSlip = f.extremumSlip, m_ExtremumValue = f.extremumValue, m_AsymptoteSlip = f.asymptoteSlip, m_AsymptoteValue = f.asymptoteValue, m_Stiffness = f.stiffness,
        };

        // Whether this object shows a wheel of the running game's, which `match` then is: read out of the frame's packet
        // once and kept for as long as that reading holds (IdentityHost.WheelsAt), whatever a script asks of it
        bool Shown
        {
            get
            {
                var host = IdentityHost.Current;
                if (host == null) return false;
                if (matchAt == 0 || matchAt != host.WheelsAt)
                {
                    matchAt = host.WheelsAt;
                    matched = host.Wheel(this, out match);
                }
                return matched;
            }
        }

        // Whether the match has this object's wheel, which a write of `member` from plain C# leaves as it is: said once a
        // member, each game (PurrKept)
        bool Kept(string member, bool call = false) => PurrKept.Kept(this, "PurrWheelCollider", member, call);
        void Set<T>(ref T field, T value, string member) => PurrKept.Set(this, "PurrWheelCollider", member, ref field, value);

        /// <summary>The object this machine moves as the wheel is, each frame: to where <see cref="GetWorldPose"/> says, on its suspension, steered and turning. How it was turned on the car is kept.</summary>
        public Transform wheelMesh
        {
            get => m_WheelMesh;
            set
            {
                if (m_WheelMesh == value) return;
                var why = WhyNotMoved(this, value);
                if (why != null)
                {
                    Debug.LogError($"Purr: {name}'s wheelMesh wasn't changed: {why}.", this);
                    return;
                }
                Leave();
                m_WheelMesh = value;
                if (awake) Follow();
            }
        }

        // The body this wheel holds up: the nearest above it, as purr unity finds it. Kept while the game runs and the
        // wheel is on, until the object or one above it is put under another
        internal PurrRigidbody Body
        {
            get
            {
                if (body != null) return body;
                var found = GetComponentInParent<PurrRigidbody>(true);
                if (Application.isPlaying && isActiveAndEnabled) body = found;
                return found;
            }
        }

        void OnTransformParentChanged() => body = null;

        /// <summary>The body it's a wheel of.</summary>
        public PurrRigidbody attachedRigidbody => Body;

        // How large the object is along its suspension, which its radius and its travel are sized by in the match
        float Scale => Mathf.Abs(transform.lossyScale.y);
        static float Unscaled(float length, float scale) => scale == 0 ? 0 : length / scale;

        // A point of this object in its body's frame, by the size that is in the world, as the match has the wheel's center;
        // and one of the match's in this object
        Vector3 InBody(Vector3 point)
        {
            var on = Body != null ? Body.transform : transform;
            return Vector3.Scale(on.InverseTransformPoint(transform.TransformPoint(point)), on.lossyScale);
        }

        Vector3 InThis(Vector3 point)
        {
            var on = Body != null ? Body.transform : transform;
            var size = on.lossyScale;
            return transform.InverseTransformPoint(on.TransformPoint(new Vector3(Unscaled(point.x, size.x), Unscaled(point.y, size.y), Unscaled(point.z, size.z))));
        }

        /// <summary>Whether it holds the body up and drives it.</summary>
        public new bool enabled { get => Shown ? match.Enabled : base.enabled; set { if (!Kept("enabled")) base.enabled = value; } }

        /// <summary>Its mass in kilograms.</summary>
        public float mass { get => Shown ? match.Mass : m_Mass; set => Set(ref m_Mass, Mathf.Max(LeastMass, value), "mass"); }

        /// <summary>Its radius.</summary>
        public float radius { get => Shown ? Unscaled(match.Radius, Scale) : m_Radius; set => Set(ref m_Radius, Mathf.Max(0f, value), "radius"); }

        /// <summary>How quickly its turning slows down by itself.</summary>
        public float wheelDampingRate { get => Shown ? match.DampingRate : m_WheelDampingRate; set => Set(ref m_WheelDampingRate, Mathf.Max(LeastDamping, value), "wheelDampingRate"); }

        /// <summary>How far its suspension can move, from pushed all the way in to hanging free.</summary>
        public float suspensionDistance { get => Shown ? Unscaled(match.SuspensionDistance, Scale) : m_SuspensionDistance; set => Set(ref m_SuspensionDistance, Mathf.Max(0f, value), "suspensionDistance"); }

        /// <summary>
        /// How far above the wheel's lowest point its forces push the body. Higher makes a car lean less.
        /// </summary>
        public float forceAppPointDistance { get => Shown ? Unscaled(match.ForceAppPointDistance, Scale) : m_ForceAppPointDistance; set => Set(ref m_ForceAppPointDistance, value, "forceAppPointDistance"); }

        /// <summary>The middle of the wheel, in the object's own space.</summary>
        public Vector3 center { get => Shown ? InThis(match.Center) : m_Center; set => Set(ref m_Center, value, "center"); }

        /// <summary>
        /// Its suspension's spring and damper, and where it rests: 0 is hanging free, and 1 is pushed all the way in.
        /// </summary>
        public JointSpring suspensionSpring
        {
            get => Shown ? new JointSpring { spring = match.Spring, damper = match.Damper, targetPosition = match.TargetPosition }
                : new JointSpring { spring = m_SuspensionSpring.spring, damper = m_SuspensionSpring.damper, targetPosition = m_SuspensionSpring.targetPosition };
            set => Set(ref m_SuspensionSpring, Held(new Spring { spring = value.spring, damper = value.damper, targetPosition = value.targetPosition }), "suspensionSpring");
        }

        /// <summary>How it grips when it speeds up or brakes.</summary>
        public WheelFrictionCurve forwardFriction { get => Shown ? match.ForwardFriction : Of(m_ForwardFriction); set => Set(ref m_ForwardFriction, Of(value), "forwardFriction"); }

        /// <summary>How it grips in a turn.</summary>
        public WheelFrictionCurve sidewaysFriction { get => Shown ? match.SidewaysFriction : Of(m_SidewaysFriction); set => Set(ref m_SidewaysFriction, Of(value), "sidewaysFriction"); }

        /// <summary>The layers it doesn't touch.</summary>
        public LayerMask excludeLayers { get => Shown ? (LayerMask)(int)~match.Mask : m_ExcludeLayers; set => Set(ref m_ExcludeLayers, value, "excludeLayers"); }

        // What drives a wheel is the match's alone, zero as it starts: nothing of it is saved, as Unity saves none
        /// <summary>The torque that turns it, in newton meters. Below 0 drives backward.</summary>
        public float motorTorque { get => Shown ? match.MotorTorque : 0; set => Kept("motorTorque"); }

        /// <summary>The torque that brakes it, in newton meters.</summary>
        public float brakeTorque { get => Shown ? match.BrakeTorque : 0; set => Kept("brakeTorque"); }

        /// <summary>How far it's steered, in degrees.</summary>
        public float steerAngle { get => Shown ? match.SteerAngle : 0; set => Kept("steerAngle"); }

        /// <summary>Whether its suspension pushes out only as fast as its spring can move it.</summary>
        public bool suspensionExpansionLimited { get => Shown && match.ExpansionLimited; set => Kept("suspensionExpansionLimited"); }

        // ...and how it is, as the last step left it
        /// <summary>How fast it turns, in degrees per second.</summary>
        public float rotationSpeed { get => Shown ? match.Spin * Mathf.Rad2Deg : 0; set => Kept("rotationSpeed"); }

        /// <summary>How fast it turns, in turns per minute.</summary>
        public float rpm => Shown ? match.Spin * 9.549296f : 0;

        /// <summary>How much of the body's mass it holds up, in kilograms.</summary>
        public float sprungMass { get => Shown ? match.SprungMass : 0; set => Kept("sprungMass"); }

        /// <summary>Whether it touches the ground.</summary>
        public bool isGrounded => Shown && match.Grounded;

        /// <summary>
        /// How many steps the body's wheels take in a tick, below a speed and above it. More is steadier and costs
        /// more. Simulated code only.
        /// </summary>
        public void ConfigureVehicleSubsteps(float speedThreshold, int stepsBelowThreshold, int stepsAboveThreshold) => Kept("ConfigureVehicleSubsteps", true);

        /// <summary>
        /// Shares the body's mass between its wheels again, after you set <c>sprungMass</c> yourself. Simulated code
        /// only.
        /// </summary>
        public void ResetSprungMasses() => Kept("ResetSprungMasses", true);

        /// <summary>What the wheel stands on, as the match's last step left it. False in the air.</summary>
        public bool GetGroundHit(out WheelHit hit)
        {
            hit = default;
            if (!Shown || !match.Grounded) return false;
            hit.point = match.Point;
            hit.normal = match.Normal;
            hit.forwardDir = match.Forward;
            hit.sidewaysDir = Vector3.Cross(match.Normal, match.Forward);
            hit.force = match.Force;
            hit.forwardSlip = match.ForwardSlip;
            hit.sidewaysSlip = match.SidewaysSlip;
            hit.collider = IdentityHost.Current.WheelGround(match);
            return true;
        }

        /// <summary>Where the wheel is and how it's turned, on its body as this frame shows it: for a wheel mesh moved by hand in a [View].</summary>
        public void GetWorldPose(out Vector3 pos, out Quaternion quat)
        {
            if (Shown) Seen(match, out pos, out quat);
            else OnBody(InBody(m_Center) - new Vector3(0, m_SuspensionDistance * Scale * (1f - m_SuspensionSpring.targetPosition), 0), Quaternion.identity, out pos, out quat);
        }

        // What the Scene view draws of the wheel: the two ends of its suspension's travel, and how large it is, in the world
        internal void Travel(out Vector3 top, out Vector3 bottom, out float worldRadius)
        {
            var shown = Shown;
            var highest = shown ? match.Center : InBody(m_Center);
            var travel = shown ? match.SuspensionDistance : m_SuspensionDistance * Scale;
            worldRadius = shown ? match.Radius : m_Radius * Scale;
            OnBody(highest, Quaternion.identity, out top, out _);
            OnBody(highest - new Vector3(0, travel, 0), Quaternion.identity, out bottom, out _);
        }

        // A place and a turn on the wheel's body, as this frame shows it, in the world
        void OnBody(Vector3 at, Quaternion turned, out Vector3 pos, out Quaternion quat)
        {
            var holds = Body;
            (holds != null ? holds.transform : transform).GetPositionAndRotation(out pos, out quat);
            pos += quat * at;
            quat *= turned;
        }

        // Where the match's wheel is and how it's turned, in the world, on its body as this frame shows it (Box3D.WheelPose)
        internal void Seen(in IdentityWheel w, out Vector3 pos, out Quaternion quat)
        {
            var at = w.Center;
            at.y += w.Compression - w.SuspensionDistance * (1f - Mathf.Clamp01(w.TargetPosition));
            float steer = w.SteerAngle * Mathf.Deg2Rad * 0.5f, roll = w.Turned * 0.5f;
            float sin = Mathf.Sin(steer), cos = Mathf.Cos(steer), over = Mathf.Sin(roll), along = Mathf.Cos(roll);
            OnBody(at, new Quaternion(cos * over, sin * along, -sin * over, cos * along), out pos, out quat);
        }

        // ---------------------------------------------------------------------------------------------------------------
        // Unity's Collider's members the simulation's wheel has nothing for: here so that code written for Unity's says why
        // where it is simulated (PCS0533, with what to write), and in plain C# reads Unity's default and sets nothing.

        [EditorBrowsable(EditorBrowsableState.Never)] public LayerMask includeLayers { get => default; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public int layerOverridePriority { get => 0; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool isTrigger { get => false; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool providesContacts { get => false; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public bool hasModifiableContacts { get => false; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public float contactOffset { get => 0.01f; set { } }
        [EditorBrowsable(EditorBrowsableState.Never)] public Vector3 ClosestPoint(Vector3 position) => position;
        [EditorBrowsable(EditorBrowsableState.Never)] public Vector3 ClosestPointOnBounds(Vector3 position) => position;
        [EditorBrowsable(EditorBrowsableState.Never)] public bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return false; }
    }

    // What the match has of a wheel, as plain C# reads it through its PurrWheelCollider (IdentityHost.Wheel): the Box3D
    // package's Wheel as the frame has it, in Unity's types. Lengths are the world's, and `Center` is from its body
    internal struct IdentityWheel
    {
        internal Vector3 Center, Point, Normal, Forward;
        internal float Radius, Mass, DampingRate, SuspensionDistance, ForceAppPointDistance, Spring, Damper, TargetPosition;
        internal float MotorTorque, BrakeTorque, SteerAngle, Spin, Turned, Compression, SprungMass, Force, ForwardSlip, SidewaysSlip;
        internal WheelFrictionCurve ForwardFriction, SidewaysFriction;
        internal long Mask;
        internal bool Enabled, ExpansionLimited, Grounded;
        internal ulong GroundBirth, GroundLineage; // The entity of what it stands on
    }

    internal abstract partial class IdentityHost
    {
        // The match's wheel of the object `of` (a PurrWheelCollider) is on, where that object shows an entity that has one
        internal virtual bool Wheel(Component of, out IdentityWheel wheel)
        {
            wheel = default;
            return false;
        }

        // ...and the collider of what it stands on, as a touch's is found: null where this machine shows none
        internal virtual Collider WheelGround(in IdentityWheel wheel) => null;
    }

    public static partial class Identities
    {
        /// <summary>
        /// This wheel as it was at the start of the tick: <c>speed = target.Previous().rpm;</c>. Reading it doesn't wait
        /// for the methods of the tick that change the wheel, and it can't be changed.
        /// </summary>
        public static PurrWheelCollider Previous(this PurrWheelCollider wheel) => throw PlainCSharp.Simulated("PurrWheelCollider.Previous");
    }
}
#endif
