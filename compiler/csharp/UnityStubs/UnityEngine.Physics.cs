// Written by `purr-cs --physics-stand-in` from the UnityEngine.PhysicsModule.dll and UnityEngine.CoreModule.dll of
// Unity 6000.0.85f2, 6000.6.12f1, 7000.0.0a22, and not by hand (compiler/csharp/Cli/PhysicsStandIn.cs): Rigidbody, ForceMode, RigidbodyConstraints, RigidbodyInterpolation, CollisionDetectionMode, QueryTriggerInteraction, LayerMask, Physics, RaycastHit, Collider, Ray, Collision, ContactPoint, Joint, HingeJoint, FixedJoint, SpringJoint, CharacterJoint, ConfigurableJoint, JointLimits, JointMotor, JointSpring, SoftJointLimit, SoftJointLimitSpring, JointDrive, ConfigurableJointMotion, RotationDriveMode, JointProjectionMode, CharacterController, CollisionFlags, ControllerColliderHit, WheelCollider, WheelHit, WheelFrictionCurve
// as those Unitys declare them, every public member any of them has but what one marks obsolete as an error, only
// its signature. The coverage test (`purr-cs --tests`, unity-physics-coverage) goes through every member of
// (Rigidbody, var rb = GetComponent<Rigidbody>();, rb), (Physics, , Physics), (RaycastHit, RaycastHit hit = default;, hit), (Ray, var ray = new Ray(v3, v3);, ray), (Collider, Physics.Raycast(v3, v3, out RaycastHit hit); var collider = hit.collider;, collider), (Collision, , collision), (ContactPoint, var contact = collision.GetContact(0);, contact), (LayerMask, LayerMask mask = default;, mask), (Joint, var joint = GetComponent<Joint>();, joint), (HingeJoint, var hinge = GetComponent<HingeJoint>();, hinge), (FixedJoint, var weld = GetComponent<FixedJoint>();, weld), (SpringJoint, var springJoint = GetComponent<SpringJoint>();, springJoint), (CharacterJoint, var character = GetComponent<CharacterJoint>();, character), (ConfigurableJoint, var configurable = GetComponent<ConfigurableJoint>();, configurable), (JointLimits, var limits = new JointLimits();, limits), (JointMotor, var motor = new JointMotor();, motor), (JointSpring, var spring = new JointSpring();, spring), (SoftJointLimit, var soft = new SoftJointLimit();, soft), (SoftJointLimitSpring, var softSpring = new SoftJointLimitSpring();, softSpring), (JointDrive, var drive = new JointDrive();, drive), (CharacterController, var controller = GetComponent<CharacterController>();, controller), (WheelCollider, var wheel = GetComponent<WheelCollider>();, wheel), (WheelHit, var wheel = GetComponent<PurrWheelCollider>(); wheel.GetGroundHit(out WheelHit met);, met), (WheelFrictionCurve, var curve = new WheelFrictionCurve();, curve): each lowers to Purr or is refused with its reason. Written again from a newer Unity, that
// test fails for what the Unity added.
//
// Left out, each for a type in it that the stand-ins have none of yet:
//   Collider.GeometryHolder
//   Collider.GetGeometry<T>()
//   Collider.attachedArticulationBody
//   Collider.bounds
//   Collider.material
//   Collider.sharedMaterial
//   Collision.GetContacts(List<ContactPoint>)
//   Collision.articulationBody
//   Collision.thisArticulationBody
//   Joint.connectedArticulationBody
//   JointDrive.mode
//   Physics.BakeMesh(EntityId, bool)
//   Physics.BakeMesh(EntityId, bool, MeshColliderCookingOptions)
//   Physics.BakeMesh(int, bool, MeshColliderCookingOptions)
//   Physics.ContactEvent (an event)
//   Physics.ContactModifyEvent (an event)
//   Physics.ContactModifyEventCCD (an event)
//   Physics.GetCurrentIntegrationInfo()
//   Physics.RebuildBroadphaseRegions(Bounds, int)
//   Physics.defaultPhysicsScene
//   Physics.simulationMode
//   Ray.ToString(string, IFormatProvider)
//   RaycastHit.articulationBody
//   RaycastHit.colliderEntityId

using System;
using System.Collections;

namespace UnityEngine
{
    public partial class Rigidbody : Component
    {
        public Rigidbody() { }
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius) { }
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier) { }
        public void AddExplosionForce(float explosionForce, Vector3 explosionPosition, float explosionRadius, float upwardsModifier, ForceMode mode) { }
        public void AddForce(Vector3 force) { }
        public void AddForce(Vector3 force, ForceMode mode) { }
        public void AddForce(float x, float y, float z) { }
        public void AddForce(float x, float y, float z, ForceMode mode) { }
        public void AddForceAtPosition(Vector3 force, Vector3 position) { }
        public void AddForceAtPosition(Vector3 force, Vector3 position, ForceMode mode) { }
        public void AddRelativeForce(Vector3 force) { }
        public void AddRelativeForce(Vector3 force, ForceMode mode) { }
        public void AddRelativeForce(float x, float y, float z) { }
        public void AddRelativeForce(float x, float y, float z, ForceMode mode) { }
        public void AddRelativeTorque(Vector3 torque) { }
        public void AddRelativeTorque(Vector3 torque, ForceMode mode) { }
        public void AddRelativeTorque(float x, float y, float z) { }
        public void AddRelativeTorque(float x, float y, float z, ForceMode mode) { }
        public void AddTorque(Vector3 torque) { }
        public void AddTorque(Vector3 torque, ForceMode mode) { }
        public void AddTorque(float x, float y, float z) { }
        public void AddTorque(float x, float y, float z, ForceMode mode) { }
        public Vector3 ClosestPointOnBounds(Vector3 position) => default;
        public Vector3 GetAccumulatedForce() => default;
        public Vector3 GetAccumulatedForce(float step) => default;
        public Vector3 GetAccumulatedTorque() => default;
        public Vector3 GetAccumulatedTorque(float step) => default;
        public Vector3 GetPointVelocity(Vector3 worldPoint) => default;
        public Vector3 GetRelativePointVelocity(Vector3 relativePoint) => default;
        public bool IsSleeping() => default;
        public void Move(Vector3 position, Quaternion rotation) { }
        public void MovePosition(Vector3 position) { }
        public void MoveRotation(Quaternion rotation) { }
        public void PublishTransform() { }
        public void ResetCenterOfMass() { }
        public void ResetInertiaTensor() { }
        [Obsolete("Please use Rigidbody.mass instead. Setting density on a Rigidbody no longer has any effect.")]
        public void SetDensity(float density) { }
        // 6000.0.85f2 only
        [Obsolete("Use Rigidbody.maxAngularVelocity instead.")]
        public void SetMaxAngularVelocity(float a) { }
        public void Sleep() { }
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public bool SweepTest(Vector3 direction, out RaycastHit hitInfo, float maxDistance, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public RaycastHit[] SweepTestAll(Vector3 direction) => default;
        public RaycastHit[] SweepTestAll(Vector3 direction, float maxDistance) => default;
        public RaycastHit[] SweepTestAll(Vector3 direction, float maxDistance, QueryTriggerInteraction queryTriggerInteraction) => default;
        public void WakeUp() { }
        public float angularDamping { get => default; set { } }
        [Obsolete("Please use Rigidbody.angularDamping instead. (UnityUpgradable) -> angularDamping")]
        public float angularDrag { get => default; set { } }
        public Vector3 angularVelocity { get => default; set { } }
        public bool automaticCenterOfMass { get => default; set { } }
        public bool automaticInertiaTensor { get => default; set { } }
        public Vector3 centerOfMass { get => default; set { } }
        public CollisionDetectionMode collisionDetectionMode { get => default; set { } }
        public RigidbodyConstraints constraints { get => default; set { } }
        public bool detectCollisions { get => default; set { } }
        [Obsolete("Please use Rigidbody.linearDamping instead. (UnityUpgradable) -> linearDamping")]
        public float drag { get => default; set { } }
        public LayerMask excludeLayers { get => default; set { } }
        public bool freezeRotation { get => default; set { } }
        public LayerMask includeLayers { get => default; set { } }
        public Vector3 inertiaTensor { get => default; set { } }
        public Quaternion inertiaTensorRotation { get => default; set { } }
        public RigidbodyInterpolation interpolation { get => default; set { } }
        public bool isKinematic { get => default; set { } }
        public float linearDamping { get => default; set { } }
        public Vector3 linearVelocity { get => default; set { } }
        public float mass { get => default; set { } }
        public float maxAngularVelocity { get => default; set { } }
        public float maxDepenetrationVelocity { get => default; set { } }
        public float maxLinearVelocity { get => default; set { } }
        public Vector3 position { get => default; set { } }
        public Quaternion rotation { get => default; set { } }
        public float sleepThreshold { get => default; set { } }
        public int solverIterations { get => default; set { } }
        public int solverVelocityIterations { get => default; set { } }
        public bool useGravity { get => default; set { } }
        [Obsolete("Please use Rigidbody.linearVelocity instead. (UnityUpgradable) -> linearVelocity")]
        public Vector3 velocity { get => default; set { } }
        public Vector3 worldCenterOfMass { get => default; }
    }

    public enum ForceMode
    {
        Force = 0,
        Acceleration = 5,
        Impulse = 1,
        VelocityChange = 2,
    }

    public enum RigidbodyConstraints
    {
        None = 0,
        FreezePositionX = 2,
        FreezePositionY = 4,
        FreezePositionZ = 8,
        FreezeRotationX = 16,
        FreezeRotationY = 32,
        FreezeRotationZ = 64,
        FreezePosition = 14,
        FreezeRotation = 112,
        FreezeAll = 126,
    }

    public enum RigidbodyInterpolation
    {
        None = 0,
        Interpolate = 1,
        Extrapolate = 2,
    }

    public enum CollisionDetectionMode
    {
        Discrete = 0,
        Continuous = 1,
        ContinuousDynamic = 2,
        ContinuousSpeculative = 3,
    }

    public enum QueryTriggerInteraction
    {
        UseGlobal = 0,
        Ignore = 1,
        Collide = 2,
    }

    public partial struct LayerMask
    {
        public static int GetMask(params string[] layerNames) => default;
        public static string LayerToName(int layer) => default;
        public static int NameToLayer(string layerName) => default;
        // 6000.6.12f1, 7000.0.0a22 only
        public override string ToString() => default;
        public static implicit operator LayerMask(int intVal) => default;
        public static implicit operator int(LayerMask mask) => default;
        public int value { get; set; }
    }

    public static partial class Physics
    {
        public const int AllLayers = -1;
        // 6000.0.85f2 only
        public static void BakeMesh(int meshID, bool convex) { }
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction) => default;
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation) => default;
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance) => default;
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance, int layerMask) => default;
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation) { hitInfo = default; return default; }
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation, float maxDistance) { hitInfo = default; return default; }
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction) => default;
        public static RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation) => default;
        public static RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance) => default;
        public static RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance, int layerMask) => default;
        public static RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results) => default;
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results, Quaternion orientation) => default;
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results, Quaternion orientation, float maxDistance) => default;
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results, Quaternion orientation, float maxDistance, int layerMask) => default;
        public static int BoxCastNonAlloc(Vector3 center, Vector3 halfExtents, Vector3 direction, RaycastHit[] results, Quaternion orientation, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction) => default;
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance) => default;
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance, int layerMask) => default;
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction) => default;
        public static RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance) => default;
        public static RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance, int layerMask) => default;
        public static RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int CapsuleCastNonAlloc(Vector3 point1, Vector3 point2, float radius, Vector3 direction, RaycastHit[] results) => default;
        public static int CapsuleCastNonAlloc(Vector3 point1, Vector3 point2, float radius, Vector3 direction, RaycastHit[] results, float maxDistance) => default;
        public static int CapsuleCastNonAlloc(Vector3 point1, Vector3 point2, float radius, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask) => default;
        public static int CapsuleCastNonAlloc(Vector3 point1, Vector3 point2, float radius, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool CheckBox(Vector3 center, Vector3 halfExtents) => default;
        public static bool CheckBox(Vector3 center, Vector3 halfExtents, Quaternion orientation) => default;
        public static bool CheckBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask) => default;
        public static bool CheckBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layermask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool CheckCapsule(Vector3 start, Vector3 end, float radius) => default;
        public static bool CheckCapsule(Vector3 start, Vector3 end, float radius, int layerMask) => default;
        public static bool CheckCapsule(Vector3 start, Vector3 end, float radius, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool CheckSphere(Vector3 position, float radius) => default;
        public static bool CheckSphere(Vector3 position, float radius, int layerMask) => default;
        public static bool CheckSphere(Vector3 position, float radius, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static Vector3 ClosestPoint(Vector3 point, Collider collider, Vector3 position, Quaternion rotation) => default;
        public static bool ComputePenetration(Collider colliderA, Vector3 positionA, Quaternion rotationA, Collider colliderB, Vector3 positionB, Quaternion rotationB, out Vector3 direction, out float distance) { direction = default; distance = default; return default; }
        public const int DefaultRaycastLayers = -5;
        public static bool GetIgnoreCollision(Collider collider1, Collider collider2) => default;
        public static bool GetIgnoreLayerCollision(int layer1, int layer2) => default;
        public static void IgnoreCollision(Collider collider1, Collider collider2) { }
        public static void IgnoreCollision(Collider collider1, Collider collider2, bool ignore) { }
        public static void IgnoreLayerCollision(int layer1, int layer2) { }
        public static void IgnoreLayerCollision(int layer1, int layer2, bool ignore) { }
        public const int IgnoreRaycastLayer = 4;
        public static bool Linecast(Vector3 start, Vector3 end) => default;
        public static bool Linecast(Vector3 start, Vector3 end, int layerMask) => default;
        public static bool Linecast(Vector3 start, Vector3 end, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool Linecast(Vector3 start, Vector3 end, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool Linecast(Vector3 start, Vector3 end, out RaycastHit hitInfo, int layerMask) { hitInfo = default; return default; }
        public static bool Linecast(Vector3 start, Vector3 end, out RaycastHit hitInfo, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static Collider[] OverlapBox(Vector3 center, Vector3 halfExtents) => default;
        public static Collider[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation) => default;
        public static Collider[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask) => default;
        public static Collider[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int OverlapBoxNonAlloc(Vector3 center, Vector3 halfExtents, Collider[] results) => default;
        public static int OverlapBoxNonAlloc(Vector3 center, Vector3 halfExtents, Collider[] results, Quaternion orientation) => default;
        public static int OverlapBoxNonAlloc(Vector3 center, Vector3 halfExtents, Collider[] results, Quaternion orientation, int mask) => default;
        public static int OverlapBoxNonAlloc(Vector3 center, Vector3 halfExtents, Collider[] results, Quaternion orientation, int mask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static Collider[] OverlapCapsule(Vector3 point0, Vector3 point1, float radius) => default;
        public static Collider[] OverlapCapsule(Vector3 point0, Vector3 point1, float radius, int layerMask) => default;
        public static Collider[] OverlapCapsule(Vector3 point0, Vector3 point1, float radius, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int OverlapCapsuleNonAlloc(Vector3 point0, Vector3 point1, float radius, Collider[] results) => default;
        public static int OverlapCapsuleNonAlloc(Vector3 point0, Vector3 point1, float radius, Collider[] results, int layerMask) => default;
        public static int OverlapCapsuleNonAlloc(Vector3 point0, Vector3 point1, float radius, Collider[] results, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static Collider[] OverlapSphere(Vector3 position, float radius) => default;
        public static Collider[] OverlapSphere(Vector3 position, float radius, int layerMask) => default;
        public static Collider[] OverlapSphere(Vector3 position, float radius, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int OverlapSphereNonAlloc(Vector3 position, float radius, Collider[] results) => default;
        public static int OverlapSphereNonAlloc(Vector3 position, float radius, Collider[] results, int layerMask) => default;
        public static int OverlapSphereNonAlloc(Vector3 position, float radius, Collider[] results, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool Raycast(Ray ray) => default;
        public static bool Raycast(Ray ray, float maxDistance) => default;
        public static bool Raycast(Ray ray, float maxDistance, int layerMask) => default;
        public static bool Raycast(Ray ray, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool Raycast(Ray ray, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public static bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static bool Raycast(Vector3 origin, Vector3 direction) => default;
        public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance) => default;
        public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance, int layerMask) => default;
        public static bool Raycast(Vector3 origin, Vector3 direction, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public static bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static RaycastHit[] RaycastAll(Ray ray) => default;
        public static RaycastHit[] RaycastAll(Ray ray, float maxDistance) => default;
        public static RaycastHit[] RaycastAll(Ray ray, float maxDistance, int layerMask) => default;
        public static RaycastHit[] RaycastAll(Ray ray, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction) => default;
        public static RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance) => default;
        public static RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance, int layerMask) => default;
        public static RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int RaycastNonAlloc(Ray ray, RaycastHit[] results) => default;
        public static int RaycastNonAlloc(Ray ray, RaycastHit[] results, float maxDistance) => default;
        public static int RaycastNonAlloc(Ray ray, RaycastHit[] results, float maxDistance, int layerMask) => default;
        public static int RaycastNonAlloc(Ray ray, RaycastHit[] results, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int RaycastNonAlloc(Vector3 origin, Vector3 direction, RaycastHit[] results) => default;
        public static int RaycastNonAlloc(Vector3 origin, Vector3 direction, RaycastHit[] results, float maxDistance) => default;
        public static int RaycastNonAlloc(Vector3 origin, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask) => default;
        public static int RaycastNonAlloc(Vector3 origin, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static void Simulate(float step) { }
        public static bool SphereCast(Ray ray, float radius) => default;
        public static bool SphereCast(Ray ray, float radius, float maxDistance) => default;
        public static bool SphereCast(Ray ray, float radius, float maxDistance, int layerMask) => default;
        public static bool SphereCast(Ray ray, float radius, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public static bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return default; }
        public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask) { hitInfo = default; return default; }
        public static bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) { hitInfo = default; return default; }
        public static RaycastHit[] SphereCastAll(Ray ray, float radius) => default;
        public static RaycastHit[] SphereCastAll(Ray ray, float radius, float maxDistance) => default;
        public static RaycastHit[] SphereCastAll(Ray ray, float radius, float maxDistance, int layerMask) => default;
        public static RaycastHit[] SphereCastAll(Ray ray, float radius, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction) => default;
        public static RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction, float maxDistance) => default;
        public static RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction, float maxDistance, int layerMask) => default;
        public static RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int SphereCastNonAlloc(Ray ray, float radius, RaycastHit[] results) => default;
        public static int SphereCastNonAlloc(Ray ray, float radius, RaycastHit[] results, float maxDistance) => default;
        public static int SphereCastNonAlloc(Ray ray, float radius, RaycastHit[] results, float maxDistance, int layerMask) => default;
        public static int SphereCastNonAlloc(Ray ray, float radius, RaycastHit[] results, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static int SphereCastNonAlloc(Vector3 origin, float radius, Vector3 direction, RaycastHit[] results) => default;
        public static int SphereCastNonAlloc(Vector3 origin, float radius, Vector3 direction, RaycastHit[] results, float maxDistance) => default;
        public static int SphereCastNonAlloc(Vector3 origin, float radius, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask) => default;
        public static int SphereCastNonAlloc(Vector3 origin, float radius, Vector3 direction, RaycastHit[] results, float maxDistance, int layerMask, QueryTriggerInteraction queryTriggerInteraction) => default;
        public static void SyncTransforms() { }
        [Obsolete("Physics.autoSimulation has been replaced by Physics.simulationMode")]
        public static bool autoSimulation { get => default; set { } }
        [Obsolete("Physics.autoSyncTransforms has been deprecated please use Physics.SyncTransforms instead to manually sync physics transforms when required.")]
        public static bool autoSyncTransforms { get => default; set { } }
        public static float bounceThreshold { get => default; set { } }
        // 6000.0.85f2 only
        [Obsolete("Please use bounceThreshold instead. (UnityUpgradable) -> bounceThreshold")]
        public static float bounceTreshold { get => default; set { } }
        public static Vector3 clothGravity { get => default; set { } }
        public static float defaultContactOffset { get => default; set { } }
        public static float defaultMaxAngularSpeed { get => default; set { } }
        public static float defaultMaxDepenetrationVelocity { get => default; set { } }
        public static int defaultSolverIterations { get => default; set { } }
        public static int defaultSolverVelocityIterations { get => default; set { } }
        // 6000.6.12f1, 7000.0.0a22 only
        public static bool generateOnTriggerStayEvents { get => default; }
        public static Vector3 gravity { get => default; set { } }
        public static bool improvedPatchFriction { get => default; set { } }
        public static float interCollisionDistance { get => default; set { } }
        public static bool interCollisionSettingsToggle { get => default; set { } }
        public static float interCollisionStiffness { get => default; set { } }
        public static bool invokeCollisionCallbacks { get => default; set { } }
        public static bool queriesHitBackfaces { get => default; set { } }
        public static bool queriesHitTriggers { get => default; set { } }
        public static bool reuseCollisionCallbacks { get => default; set { } }
        public static float sleepThreshold { get => default; set { } }
        // 6000.0.85f2 only
        [Obsolete("Please use Physics.defaultSolverIterations instead. (UnityUpgradable) -> defaultSolverIterations")]
        public static int solverIterationCount { get => default; set { } }
        // 6000.0.85f2 only
        [Obsolete("Please use Physics.defaultSolverVelocityIterations instead. (UnityUpgradable) -> defaultSolverVelocityIterations")]
        public static int solverVelocityIterationCount { get => default; set { } }
    }

    public partial struct RaycastHit
    {
        public Vector3 barycentricCoordinate { get; set; }
        public Collider collider { get => default; }
        // 6000.0.85f2 only
        public int colliderInstanceID { get => default; }
        public float distance { get; set; }
        public Vector2 lightmapCoord { get => default; }
        public Vector3 normal { get; set; }
        public Vector3 point { get; set; }
        public Rigidbody rigidbody { get => default; }
        public Vector2 textureCoord { get => default; }
        // 6000.0.85f2 only
        [Obsolete("Use textureCoord2 instead. (UnityUpgradable) -> textureCoord2")]
        public Vector2 textureCoord1 { get => default; }
        public Vector2 textureCoord2 { get => default; }
        public Transform transform { get => default; }
        public int triangleIndex { get => default; }
    }

    public partial class Collider : Component
    {
        public Collider() { }
        public Vector3 ClosestPoint(Vector3 position) => default;
        public Vector3 ClosestPointOnBounds(Vector3 position) => default;
        public bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance) { hitInfo = default; return default; }
        public Rigidbody attachedRigidbody { get => default; }
        public float contactOffset { get => default; set { } }
        public bool enabled { get => default; set { } }
        public LayerMask excludeLayers { get => default; set { } }
        public bool hasModifiableContacts { get => default; set { } }
        public LayerMask includeLayers { get => default; set { } }
        public bool isTrigger { get => default; set { } }
        public int layerOverridePriority { get => default; set { } }
        public bool providesContacts { get => default; set { } }
    }

    public partial struct Ray
    {
        public Ray(Vector3 origin, Vector3 direction) { this = default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Ray(in Vector3 origin, in Vector3 direction) { this = default; }
        public Vector3 GetPoint(float distance) => default;
        public override string ToString() => default;
        public string ToString(string format) => default;
        public Vector3 direction { get => default; set { } }
        public Vector3 origin { get => default; set { } }
    }

    public partial class Collision
    {
        public Collision() { }
        public ContactPoint GetContact(int index) => default;
        public int GetContacts(ContactPoint[] contacts) => default;
        // 6000.0.85f2 only
        [Obsolete("Do not use Collision.GetEnumerator(), enumerate using non-allocating array returned by Collision.GetContacts() or enumerate using Collision.GetContact(index) instead.")]
        public IEnumerator GetEnumerator() => default;
        // 6000.6.12f1, 7000.0.0a22 only
        public Vector3 angularVelocity { get => default; }
        public Component body { get => default; }
        public Collider collider { get => default; }
        public int contactCount { get => default; }
        public ContactPoint[] contacts { get => default; }
        public GameObject gameObject { get => default; }
        // 6000.0.85f2 only
        [Obsolete("Use Collision.relativeVelocity instead. (UnityUpgradable) -> relativeVelocity")]
        public Vector3 impactForceSum { get => default; }
        public Vector3 impulse { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Vector3 linearVelocity { get => default; }
        // 6000.0.85f2 only
        [Obsolete("Please use Collision.rigidbody, Collision.transform or Collision.collider instead")]
        public Component other { get => default; }
        public Vector3 relativeVelocity { get => default; }
        public Rigidbody rigidbody { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Vector3 thisAngularVelocity { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Component thisBody { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Collider thisCollider { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public GameObject thisGameObject { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Vector3 thisLinearVelocity { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Rigidbody thisRigidbody { get => default; }
        // 6000.6.12f1, 7000.0.0a22 only
        public Transform thisTransform { get => default; }
        public Transform transform { get => default; }
    }

    public partial struct ContactPoint
    {
        public Vector3 impulse { get => default; }
        public Vector3 normal { get => default; }
        public Collider otherCollider { get => default; }
        public Vector3 point { get => default; }
        public float separation { get => default; }
        public Collider thisCollider { get => default; }
    }

    public partial class ArticulationBody : Behaviour
    {
    }

    public partial class Joint : Component
    {
        public Joint() { }
        public Vector3 anchor { get => default; set { } }
        public bool autoConfigureConnectedAnchor { get => default; set { } }
        // 7000.0.0a22 only
        public bool autoConfigureConnectedOrientation { get => default; set { } }
        public Vector3 axis { get => default; set { } }
        public float breakForce { get => default; set { } }
        public float breakTorque { get => default; set { } }
        public Vector3 connectedAnchor { get => default; set { } }
        public Rigidbody connectedBody { get => default; set { } }
        public float connectedMassScale { get => default; set { } }
        // 7000.0.0a22 only
        public Quaternion connectedOrientation { get => default; set { } }
        public Vector3 currentForce { get => default; }
        public Vector3 currentTorque { get => default; }
        public bool enableCollision { get => default; set { } }
        public bool enablePreprocessing { get => default; set { } }
        public float massScale { get => default; set { } }
    }

    public partial class HingeJoint : Joint
    {
        public HingeJoint() { }
        public float angle { get => default; }
        public bool extendedLimits { get => default; set { } }
        public JointLimits limits { get => default; set { } }
        public JointMotor motor { get => default; set { } }
        public JointSpring spring { get => default; set { } }
        public bool useAcceleration { get => default; set { } }
        public bool useLimits { get => default; set { } }
        public bool useMotor { get => default; set { } }
        public bool useSpring { get => default; set { } }
        public float velocity { get => default; }
    }

    public partial class FixedJoint : Joint
    {
        public FixedJoint() { }
    }

    public partial class SpringJoint : Joint
    {
        public SpringJoint() { }
        public float damper { get => default; set { } }
        public float maxDistance { get => default; set { } }
        public float minDistance { get => default; set { } }
        public float spring { get => default; set { } }
        public float tolerance { get => default; set { } }
    }

    public partial class CharacterJoint : Joint
    {
        public CharacterJoint() { }
        public bool enableProjection { get => default; set { } }
        public SoftJointLimit highTwistLimit { get => default; set { } }
        public SoftJointLimit lowTwistLimit { get => default; set { } }
        public float projectionAngle { get => default; set { } }
        public float projectionDistance { get => default; set { } }
        public SoftJointLimit swing1Limit { get => default; set { } }
        public SoftJointLimit swing2Limit { get => default; set { } }
        public Vector3 swingAxis { get => default; set { } }
        public SoftJointLimitSpring swingLimitSpring { get => default; set { } }
        public SoftJointLimitSpring twistLimitSpring { get => default; set { } }
    }

    public partial class ConfigurableJoint : Joint
    {
        public ConfigurableJoint() { }
        public JointDrive angularXDrive { get => default; set { } }
        public SoftJointLimitSpring angularXLimitSpring { get => default; set { } }
        public ConfigurableJointMotion angularXMotion { get => default; set { } }
        public SoftJointLimit angularYLimit { get => default; set { } }
        public ConfigurableJointMotion angularYMotion { get => default; set { } }
        public JointDrive angularYZDrive { get => default; set { } }
        public SoftJointLimitSpring angularYZLimitSpring { get => default; set { } }
        public SoftJointLimit angularZLimit { get => default; set { } }
        public ConfigurableJointMotion angularZMotion { get => default; set { } }
        public bool configuredInWorldSpace { get => default; set { } }
        public SoftJointLimit highAngularXLimit { get => default; set { } }
        public SoftJointLimit linearLimit { get => default; set { } }
        public SoftJointLimitSpring linearLimitSpring { get => default; set { } }
        public SoftJointLimit lowAngularXLimit { get => default; set { } }
        public float projectionAngle { get => default; set { } }
        public float projectionDistance { get => default; set { } }
        public JointProjectionMode projectionMode { get => default; set { } }
        public RotationDriveMode rotationDriveMode { get => default; set { } }
        public Vector3 secondaryAxis { get => default; set { } }
        public JointDrive slerpDrive { get => default; set { } }
        public bool swapBodies { get => default; set { } }
        public Vector3 targetAngularVelocity { get => default; set { } }
        public Vector3 targetPosition { get => default; set { } }
        public Quaternion targetRotation { get => default; set { } }
        public Vector3 targetVelocity { get => default; set { } }
        public JointDrive xDrive { get => default; set { } }
        public ConfigurableJointMotion xMotion { get => default; set { } }
        public JointDrive yDrive { get => default; set { } }
        public ConfigurableJointMotion yMotion { get => default; set { } }
        public JointDrive zDrive { get => default; set { } }
        public ConfigurableJointMotion zMotion { get => default; set { } }
    }

    public partial struct JointLimits
    {
        public float bounceMinVelocity { get; set; }
        public float bounciness { get; set; }
        public float contactDistance { get; set; }
        public float max { get; set; }
        public float min { get; set; }
    }

    public partial struct JointMotor
    {
        public float force { get; set; }
        public bool freeSpin { get; set; }
        public float targetVelocity { get; set; }
    }

    public partial struct JointSpring
    {
        public float damper;
        public float spring;
        public float targetPosition;
    }

    public partial struct SoftJointLimit
    {
        public float bounciness { get; set; }
        public float contactDistance { get; set; }
        public float limit { get; set; }
    }

    public partial struct SoftJointLimitSpring
    {
        public float damper { get; set; }
        public float spring { get; set; }
    }

    public partial struct JointDrive
    {
        public float maximumForce { get; set; }
        public float positionDamper { get; set; }
        public float positionSpring { get; set; }
        public bool useAcceleration { get; set; }
    }

    public enum ConfigurableJointMotion
    {
        Locked = 0,
        Limited = 1,
        Free = 2,
    }

    public enum RotationDriveMode
    {
        XYAndZ = 0,
        Slerp = 1,
    }

    public enum JointProjectionMode
    {
        None = 0,
        PositionAndRotation = 1,
    }

    public partial class CharacterController : Collider
    {
        public CharacterController() { }
        public CollisionFlags Move(Vector3 motion) => default;
        public bool SimpleMove(Vector3 speed) => default;
        public Vector3 center { get => default; set { } }
        public CollisionFlags collisionFlags { get => default; }
        public bool detectCollisions { get => default; set { } }
        public bool enableOverlapRecovery { get => default; set { } }
        public float height { get => default; set { } }
        public bool isGrounded { get => default; }
        public float minMoveDistance { get => default; set { } }
        public float radius { get => default; set { } }
        public float skinWidth { get => default; set { } }
        public float slopeLimit { get => default; set { } }
        public float stepOffset { get => default; set { } }
        public Vector3 velocity { get => default; }
    }

    public enum CollisionFlags
    {
        None = 0,
        Sides = 1,
        Above = 2,
        Below = 4,
        CollidedSides = 1,
        CollidedAbove = 2,
        CollidedBelow = 4,
    }

    public partial class ControllerColliderHit
    {
        public ControllerColliderHit() { }
        public Collider collider { get => default; }
        public CharacterController controller { get => default; }
        public GameObject gameObject { get => default; }
        public Vector3 moveDirection { get => default; }
        public float moveLength { get => default; }
        public Vector3 normal { get => default; }
        public Vector3 point { get => default; }
        public Rigidbody rigidbody { get => default; }
        public Transform transform { get => default; }
    }

    public partial class WheelCollider : Collider
    {
        public WheelCollider() { }
        public void ConfigureVehicleSubsteps(float speedThreshold, int stepsBelowThreshold, int stepsAboveThreshold) { }
        public bool GetGroundHit(out WheelHit hit) { hit = default; return default; }
        public void GetWorldPose(out Vector3 pos, out Quaternion quat) { pos = default; quat = default; }
        public void ResetSprungMasses() { }
        public float brakeTorque { get => default; set { } }
        public Vector3 center { get => default; set { } }
        public float forceAppPointDistance { get => default; set { } }
        public WheelFrictionCurve forwardFriction { get => default; set { } }
        public bool isGrounded { get => default; }
        public float mass { get => default; set { } }
        public float motorTorque { get => default; set { } }
        public float radius { get => default; set { } }
        public float rotationSpeed { get => default; set { } }
        public float rpm { get => default; }
        public WheelFrictionCurve sidewaysFriction { get => default; set { } }
        public float sprungMass { get => default; set { } }
        public float steerAngle { get => default; set { } }
        public float suspensionDistance { get => default; set { } }
        public bool suspensionExpansionLimited { get => default; set { } }
        public JointSpring suspensionSpring { get => default; set { } }
        public float wheelDampingRate { get => default; set { } }
    }

    public partial struct WheelHit
    {
        public Collider collider { get; set; }
        public float force { get; set; }
        public Vector3 forwardDir { get; set; }
        public float forwardSlip { get; set; }
        public Vector3 normal { get; set; }
        public Vector3 point { get; set; }
        public Vector3 sidewaysDir { get; set; }
        public float sidewaysSlip { get; set; }
    }

    public partial struct WheelFrictionCurve
    {
        public float asymptoteSlip { get; set; }
        public float asymptoteValue { get; set; }
        public float extremumSlip { get; set; }
        public float extremumValue { get; set; }
        public float stiffness { get; set; }
    }
}
