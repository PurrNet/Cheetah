// Written by `purr-cs --physics2d-stand-in` from the UnityEngine.Physics2DModule.dll and UnityEngine.CoreModule.dll of
// Unity 6000.0.85f2, 6000.6.3f1, 7000.0.0a22, and not by hand (compiler/csharp/Cli/PhysicsStandIn.cs): Rigidbody2D, ForceMode2D, RigidbodyType2D, RigidbodyConstraints2D, RigidbodyInterpolation2D, RigidbodySleepMode2D, CollisionDetectionMode2D, PhysicsMaterial2D, PhysicsMaterialCombine2D, Collider2D, ContactFilter2D, RaycastHit2D, ContactPoint2D, ColliderDistance2D, Collision2D, Physics2D, CapsuleDirection2D, BoxCollider2D, Effector2D, PlatformEffector2D
// as those Unitys declare them, every public member any of them has but what one marks obsolete as an error, only
// its signature. The coverage test (`purr-cs --tests`, unity-physics2d-coverage) goes through every member of
// Rigidbody2D, Physics2D, RaycastHit2D, Collider2D, Collision2D, ContactPoint2D, ContactFilter2D: each lowers to Purr or is refused with its reason. Written again from a newer Unity, that
// test fails for what the Unity added.
//
// Left out, each for a type in it that the stand-ins have none of yet:
//   Collider2D.Cast(Vector2, ContactFilter2D, float, bool, Allocator)
//   Collider2D.Cast(Vector2, float, Vector2, ContactFilter2D, float, bool, Allocator)
//   Collider2D.GetContactColliders(ContactFilter2D, Allocator)
//   Collider2D.GetContacts(ContactFilter2D, Allocator)
//   Collider2D.GetShapeBounds(List<Bounds>, bool, bool)
//   Collider2D.GetShapes(PhysicsShapeGroup2D)
//   Collider2D.GetShapes(PhysicsShapeGroup2D, int, int)
//   Collider2D.Overlap(ContactFilter2D, Allocator)
//   Collider2D.Overlap(Vector2, float, ContactFilter2D, Allocator)
//   Collider2D.Raycast(Vector2, ContactFilter2D, float, Allocator)
//   Collider2D.bounds
//   Collider2D.composite
//   Collider2D.compositeOperation
//   Collider2D.errorState
//   Physics2D.BoxCast(Vector2, Vector2, float, Vector2, ContactFilter2D, float, Allocator)
//   Physics2D.CapsuleCast(Vector2, Vector2, CapsuleDirection2D, float, Vector2, ContactFilter2D, float, Allocator)
//   Physics2D.CircleCast(Vector2, float, Vector2, ContactFilter2D, float, Allocator)
//   Physics2D.GetContactColliders(Collider2D, ContactFilter2D, Allocator)
//   Physics2D.GetContactColliders(Rigidbody2D, ContactFilter2D, Allocator)
//   Physics2D.GetContacts(Collider2D, Collider2D, ContactFilter2D, Allocator)
//   Physics2D.GetContacts(Collider2D, ContactFilter2D, Allocator)
//   Physics2D.GetContacts(Rigidbody2D, ContactFilter2D, Allocator)
//   Physics2D.GetRayIntersection(Ray, float, int, Allocator)
//   Physics2D.Linecast(Vector2, Vector2, ContactFilter2D, Allocator)
//   Physics2D.OverlapArea(Vector2, Vector2, ContactFilter2D, Allocator)
//   Physics2D.OverlapBox(Vector2, Vector2, float, ContactFilter2D, Allocator)
//   Physics2D.OverlapCapsule(Vector2, Vector2, CapsuleDirection2D, float, ContactFilter2D, Allocator)
//   Physics2D.OverlapCircle(Vector2, float, ContactFilter2D, Allocator)
//   Physics2D.OverlapCollider(Collider2D, ContactFilter2D, Allocator)
//   Physics2D.OverlapCollider(Vector2, float, Collider2D, ContactFilter2D, Allocator)
//   Physics2D.OverlapPoint(Vector2, ContactFilter2D, Allocator)
//   Physics2D.Raycast(Vector2, Vector2, ContactFilter2D, float, Allocator)
//   Physics2D.defaultPhysicsScene
//   Physics2D.jobOptions
//   Physics2D.simulationMode
//   Rigidbody2D.Cast(Vector2, ContactFilter2D, float, Allocator)
//   Rigidbody2D.Cast(Vector2, float, Vector2, ContactFilter2D, float, Allocator)
//   Rigidbody2D.GetAttachedColliders(bool, Allocator)
//   Rigidbody2D.GetContactColliders(ContactFilter2D, Allocator)
//   Rigidbody2D.GetContacts(ContactFilter2D, Allocator)
//   Rigidbody2D.GetShapes(PhysicsShapeGroup2D)
//   Rigidbody2D.Slide(Vector2, float, Rigidbody2D.SlideMovement)

using System;
using System.Collections;
using System.Collections.Generic;

namespace UnityEngine
{
    public partial class Rigidbody2D : Component
    {
        public Rigidbody2D() { }
        public void AddForce(Vector2 force) { }
        public void AddForce(Vector2 force, ForceMode2D mode = 0) { }
        public void AddForceAtPosition(Vector2 force, Vector2 position) { }
        public void AddForceAtPosition(Vector2 force, Vector2 position, ForceMode2D mode) { }
        public void AddForceX(float force, ForceMode2D mode = 0) { }
        public void AddForceY(float force, ForceMode2D mode = 0) { }
        public void AddRelativeForce(Vector2 relativeForce) { }
        public void AddRelativeForce(Vector2 relativeForce, ForceMode2D mode = 0) { }
        public void AddRelativeForceX(float force, ForceMode2D mode = 0) { }
        public void AddRelativeForceY(float force, ForceMode2D mode = 0) { }
        public void AddTorque(float torque) { }
        public void AddTorque(float torque, ForceMode2D mode) { }
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance = float.PositiveInfinity) => default;
        public int Cast(Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results, float distance) => default;
        public int Cast(Vector2 position, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public int Cast(Vector2 position, float angle, Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public Vector2 ClosestPoint(Vector2 position) => default;
        public ColliderDistance2D Distance(Collider2D collider) => default;
        public ColliderDistance2D Distance(Vector2 thisPosition, float thisAngle, Collider2D collider, Vector2 position, float angle) => default;
        public int GetAttachedColliders(Collider2D[] results) => default;
        public int GetAttachedColliders(Collider2D[] results, bool findTriggers = true) => default;
        public int GetAttachedColliders(List<Collider2D> results) => default;
        public int GetAttachedColliders(List<Collider2D> results, bool findTriggers = true) => default;
        public int GetContacts(Collider2D[] colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, Collider2D[] colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, ContactPoint2D[] contacts) => default;
        public int GetContacts(ContactFilter2D contactFilter, List<Collider2D> colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => default;
        public int GetContacts(ContactPoint2D[] contacts) => default;
        public int GetContacts(List<Collider2D> colliders) => default;
        public int GetContacts(List<ContactPoint2D> contacts) => default;
        public Vector2 GetPoint(Vector2 point) => default;
        public Vector2 GetPointVelocity(Vector2 point) => default;
        public Vector2 GetRelativePoint(Vector2 relativePoint) => default;
        public Vector2 GetRelativePointVelocity(Vector2 relativePoint) => default;
        public Vector2 GetRelativeVector(Vector2 relativeVector) => default;
        public Vector2 GetVector(Vector2 vector) => default;
        public bool IsAwake() => default;
        public bool IsSleeping() => default;
        public bool IsTouching(Collider2D collider) => default;
        public bool IsTouching(Collider2D collider, ContactFilter2D contactFilter) => default;
        public bool IsTouching(ContactFilter2D contactFilter) => default;
        public bool IsTouchingLayers() => default;
        public bool IsTouchingLayers(int layerMask = -1) => default;
        public void MovePosition(Vector2 position) { }
        public void MovePositionAndRotation(Vector2 position, Quaternion rotation) { }
        public void MovePositionAndRotation(Vector2 position, float angle) { }
        public void MoveRotation(Quaternion rotation) { }
        public void MoveRotation(float angle) { }
        public int Overlap(ContactFilter2D contactFilter, Collider2D[] results) => default;
        public int Overlap(ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public int Overlap(List<Collider2D> results) => default;
        public int Overlap(Vector2 position, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public int Overlap(Vector2 position, float angle, List<Collider2D> results) => default;
        [Obsolete("OverlapCollider has been deprecated. Please use Overlap (UnityUpgradable) -> Overlap(*)")]
        public int OverlapCollider(ContactFilter2D contactFilter, Collider2D[] results) => default;
        [Obsolete("OverlapCollider has been deprecated. Please use Overlap (UnityUpgradable) -> Overlap(*)")]
        public int OverlapCollider(ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public bool OverlapPoint(Vector2 point) => default;
        public void SetRotation(Quaternion rotation) { }
        public void SetRotation(float angle) { }
        public void Sleep() { }
        public void WakeUp() { }
        public float angularDamping { get => default; set { } }
        [Obsolete("angularDrag has been deprecated. Please use angularDamping. (UnityUpgradable) -> angularDamping")]
        public float angularDrag { get => default; set { } }
        public float angularVelocity { get => default; set { } }
        public int attachedColliderCount { get => default; }
        public RigidbodyType2D bodyType { get => default; set { } }
        public Vector2 centerOfMass { get => default; set { } }
        public CollisionDetectionMode2D collisionDetectionMode { get => default; set { } }
        public RigidbodyConstraints2D constraints { get => default; set { } }
        [Obsolete("drag has been deprecated. Please use linearDamping. (UnityUpgradable) -> linearDamping")]
        public float drag { get => default; set { } }
        public LayerMask excludeLayers { get => default; set { } }
        public bool freezeRotation { get => default; set { } }
        public float gravityScale { get => default; set { } }
        public LayerMask includeLayers { get => default; set { } }
        public float inertia { get => default; set { } }
        public RigidbodyInterpolation2D interpolation { get => default; set { } }
        [Obsolete("isKinematic has been deprecated. Please use bodyType.")]
        public bool isKinematic { get => default; set { } }
        public float linearDamping { get => default; set { } }
        public Vector2 linearVelocity { get => default; set { } }
        public float linearVelocityX { get => default; set { } }
        public float linearVelocityY { get => default; set { } }
        public Matrix4x4 localToWorldMatrix { get => default; }
        public float mass { get => default; set { } }
        public Vector2 position { get => default; set { } }
        public float rotation { get => default; set { } }
        public PhysicsMaterial2D sharedMaterial { get => default; set { } }
        public bool simulated { get => default; set { } }
        public RigidbodySleepMode2D sleepMode { get => default; set { } }
        public Vector2 totalForce { get => default; set { } }
        public float totalTorque { get => default; set { } }
        public bool useAutoMass { get => default; set { } }
        public bool useFullKinematicContacts { get => default; set { } }
        [Obsolete("velocity has been deprecated. Please use linearVelocity. (UnityUpgradable) -> linearVelocity")]
        public Vector2 velocity { get => default; set { } }
        [Obsolete("velocityX has been deprecated. Please use linearVelocityX. (UnityUpgradable) -> linearVelocityX")]
        public float velocityX { get => default; set { } }
        [Obsolete("velocityY has been deprecated. Please use linearVelocityY (UnityUpgradable) -> linearVelocityY")]
        public float velocityY { get => default; set { } }
        public Vector2 worldCenterOfMass { get => default; }
    }

    public enum ForceMode2D
    {
        Force = 0,
        Impulse = 1,
    }

    public enum RigidbodyType2D
    {
        Dynamic = 0,
        Kinematic = 1,
        Static = 2,
    }

    public enum RigidbodyConstraints2D
    {
        None = 0,
        FreezePositionX = 1,
        FreezePositionY = 2,
        FreezeRotation = 4,
        FreezePosition = 3,
        FreezeAll = 7,
    }

    public enum RigidbodyInterpolation2D
    {
        None = 0,
        Interpolate = 1,
        Extrapolate = 2,
    }

    public enum RigidbodySleepMode2D
    {
        NeverSleep = 0,
        StartAwake = 1,
        StartAsleep = 2,
    }

    public enum CollisionDetectionMode2D
    {
        Discrete = 0,
        Continuous = 1,
    }

    public partial class PhysicsMaterial2D : Component
    {
        public PhysicsMaterial2D() { }
        public PhysicsMaterial2D(string name) { }
        public static float GetCombinedValues(float valueA, float valueB, PhysicsMaterialCombine2D materialCombineA, PhysicsMaterialCombine2D materialCombineB) => default;
        public PhysicsMaterialCombine2D bounceCombine { get => default; set { } }
        public float bounciness { get => default; set { } }
        public float friction { get => default; set { } }
        public PhysicsMaterialCombine2D frictionCombine { get => default; set { } }
    }

    public enum PhysicsMaterialCombine2D
    {
        Average = 0,
        Mean = 1,
        Multiply = 2,
        Minimum = 3,
        Maximum = 4,
    }

    public partial class Collider2D : Behaviour
    {
        public Collider2D() { }
        // 6000.6.3f1, 7000.0.0a22 only
        public bool CanContact(Collider2D collider) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity, bool ignoreSiblingColliders = true) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public int Cast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance, bool ignoreSiblingColliders) => default;
        public int Cast(Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity, bool ignoreSiblingColliders = true) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results, float distance) => default;
        public int Cast(Vector2 direction, RaycastHit2D[] results, float distance, bool ignoreSiblingColliders) => default;
        public int Cast(Vector2 position, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity, bool ignoreSiblingColliders = true) => default;
        public int Cast(Vector2 position, float angle, Vector2 direction, List<RaycastHit2D> results, float distance = float.PositiveInfinity, bool ignoreSiblingColliders = true) => default;
        public Vector2 ClosestPoint(Vector2 position) => default;
        public Mesh CreateMesh(bool useBodyPosition, bool useBodyRotation) => default;
        public Mesh CreateMesh(bool useBodyPosition, bool useBodyRotation, bool useDelaunay = true) => default;
        public ColliderDistance2D Distance(Collider2D collider) => default;
        public ColliderDistance2D Distance(Vector2 thisPosition, float thisAngle, Collider2D collider, Vector2 position, float angle) => default;
        public int GetContacts(Collider2D[] colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, Collider2D[] colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, ContactPoint2D[] contacts) => default;
        public int GetContacts(ContactFilter2D contactFilter, List<Collider2D> colliders) => default;
        public int GetContacts(ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => default;
        public int GetContacts(ContactPoint2D[] contacts) => default;
        public int GetContacts(List<Collider2D> colliders) => default;
        public int GetContacts(List<ContactPoint2D> contacts) => default;
        public uint GetShapeHash() => default;
        public bool IsTouching(Collider2D collider) => default;
        public bool IsTouching(Collider2D collider, ContactFilter2D contactFilter) => default;
        public bool IsTouching(ContactFilter2D contactFilter) => default;
        public bool IsTouchingLayers() => default;
        public bool IsTouchingLayers(int layerMask) => default;
        public int Overlap(ContactFilter2D contactFilter, Collider2D[] results) => default;
        public int Overlap(ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public int Overlap(List<Collider2D> results) => default;
        public int Overlap(Vector2 position, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public int Overlap(Vector2 position, float angle, List<Collider2D> results) => default;
        [Obsolete("OverlapCollider has been deprecated. Please use Overlap. (UnityUpgradable) -> Overlap(*)")]
        public int OverlapCollider(ContactFilter2D contactFilter, Collider2D[] results) => default;
        [Obsolete("OverlapCollider has been deprecated. Please use Overlap. (UnityUpgradable) -> Overlap(*)")]
        public int OverlapCollider(ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public bool OverlapPoint(Vector2 point) => default;
        public int Raycast(Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public int Raycast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public int Raycast(Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public int Raycast(Vector2 direction, RaycastHit2D[] results) => default;
        public int Raycast(Vector2 direction, RaycastHit2D[] results, float distance) => default;
        public int Raycast(Vector2 direction, RaycastHit2D[] results, float distance, int layerMask) => default;
        public int Raycast(Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth) => default;
        public int Raycast(Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public Rigidbody2D attachedRigidbody { get => default; }
        public PhysicsMaterialCombine2D bounceCombine { get => default; }
        public float bounciness { get => default; }
        public LayerMask callbackLayers { get => default; set { } }
        public bool compositeCapable { get => default; }
        public int compositeOrder { get => default; set { } }
        public LayerMask contactCaptureLayers { get => default; set { } }
        // 6000.6.3f1, 7000.0.0a22 only
        public LayerMask contactMask { get => default; }
        public float density { get => default; set { } }
        public LayerMask excludeLayers { get => default; set { } }
        public LayerMask forceReceiveLayers { get => default; set { } }
        public LayerMask forceSendLayers { get => default; set { } }
        public float friction { get => default; }
        public PhysicsMaterialCombine2D frictionCombine { get => default; }
        public LayerMask includeLayers { get => default; set { } }
        public bool isTrigger { get => default; set { } }
        public int layerOverridePriority { get => default; set { } }
        public Matrix4x4 localToWorldMatrix { get => default; }
        public Vector2 offset { get => default; set { } }
        public int shapeCount { get => default; }
        public PhysicsMaterial2D sharedMaterial { get => default; set { } }
        [Obsolete("usedByComposite has been deprecated. Please use compositeOperation.")]
        public bool usedByComposite { get => default; set { } }
        public bool usedByEffector { get => default; set { } }
    }

    public partial struct ContactFilter2D
    {
        public void ClearDepth() { }
        public void ClearLayerMask() { }
        public void ClearNormalAngle() { }
        public bool IsFilteringDepth(GameObject obj) => default;
        public bool IsFilteringLayerMask(GameObject obj) => default;
        public bool IsFilteringNormalAngle(Vector2 normal) => default;
        public bool IsFilteringNormalAngle(float angle) => default;
        public bool IsFilteringTrigger(Collider2D collider) => default;
        [Obsolete("ContactFilter2D.NoFilter method has been deprecated. Please use the static ContactFilter2D.noFilter property.")]
        public ContactFilter2D NoFilter() => default;
        public const float NormalAngleUpperLimit = 359.9999f;
        public void SetDepth(float minDepth, float maxDepth) { }
        public void SetLayerMask(LayerMask layerMask) { }
        public void SetNormalAngle(float minNormalAngle, float maxNormalAngle) { }
        public bool isFiltering { get => default; }
        public LayerMask layerMask;
        public float maxDepth;
        public float maxNormalAngle;
        public float minDepth;
        public float minNormalAngle;
        // 6000.6.3f1, 7000.0.0a22 only
        public static ContactFilter2D noFilter { get => default; }
        public bool useDepth;
        public bool useLayerMask;
        public bool useNormalAngle;
        public bool useOutsideDepth;
        public bool useOutsideNormalAngle;
        public bool useTriggers;
    }

    public partial struct RaycastHit2D
    {
        public int CompareTo(RaycastHit2D other) => default;
        public Vector2 centroid { get => default; set { } }
        public Collider2D collider { get => default; }
        public float distance { get => default; set { } }
        public float fraction { get => default; set { } }
        public Vector2 normal { get => default; set { } }
        public static implicit operator bool(RaycastHit2D hit) => default;
        public Vector2 point { get => default; set { } }
        public Rigidbody2D rigidbody { get => default; }
        public Transform transform { get => default; }
    }

    public partial struct ContactPoint2D
    {
        public float bounciness { get => default; }
        public Collider2D collider { get => default; }
        public bool enabled { get => default; }
        public float friction { get => default; }
        public Vector2 normal { get => default; }
        public float normalImpulse { get => default; }
        public Collider2D otherCollider { get => default; }
        public Rigidbody2D otherRigidbody { get => default; }
        public Vector2 point { get => default; }
        public Vector2 relativeVelocity { get => default; }
        public Rigidbody2D rigidbody { get => default; }
        public float separation { get => default; }
        public float tangentImpulse { get => default; }
    }

    public partial struct ColliderDistance2D
    {
        public float distance { get => default; set { } }
        public bool isOverlapped { get => default; }
        public bool isValid { get => default; set { } }
        public Vector2 normal { get => default; }
        public Vector2 pointA { get => default; set { } }
        public Vector2 pointB { get => default; set { } }
    }

    public partial class Collision2D
    {
        public Collision2D() { }
        public ContactPoint2D GetContact(int index) => default;
        public int GetContacts(ContactPoint2D[] contacts) => default;
        public int GetContacts(List<ContactPoint2D> contacts) => default;
        public Collider2D collider { get => default; }
        public int contactCount { get => default; }
        public ContactPoint2D[] contacts { get => default; }
        public bool enabled { get => default; }
        public GameObject gameObject { get => default; }
        public Collider2D otherCollider { get => default; }
        public Rigidbody2D otherRigidbody { get => default; }
        public Vector2 relativeVelocity { get => default; }
        public Rigidbody2D rigidbody { get => default; }
        public Transform transform { get => default; }
    }

    public static partial class Physics2D
    {
        public const int AllLayers = -1;
        public static RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction) => default;
        public static RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance) => default;
        public static RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static int BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public static int BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public static int BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public static RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction) => default;
        public static RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance) => default;
        public static RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("BoxCastNonAlloc has been deprecated. Please use BoxCast.")]
        public static int BoxCastNonAlloc(Vector2 origin, Vector2 size, float angle, Vector2 direction, RaycastHit2D[] results) => default;
        [Obsolete("BoxCastNonAlloc has been deprecated. Please use BoxCast.")]
        public static int BoxCastNonAlloc(Vector2 origin, Vector2 size, float angle, Vector2 direction, RaycastHit2D[] results, float distance) => default;
        [Obsolete("BoxCastNonAlloc has been deprecated. Please use BoxCast.")]
        public static int BoxCastNonAlloc(Vector2 origin, Vector2 size, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask) => default;
        [Obsolete("BoxCastNonAlloc has been deprecated. Please use BoxCast.")]
        public static int BoxCastNonAlloc(Vector2 origin, Vector2 size, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth) => default;
        [Obsolete("BoxCastNonAlloc has been deprecated. Please use BoxCast.")]
        public static int BoxCastNonAlloc(Vector2 origin, Vector2 size, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction) => default;
        public static RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance) => default;
        public static RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static int CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public static int CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public static int CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public static RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction) => default;
        public static RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance) => default;
        public static RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("CapsuleCastNonAlloc has been deprecated. Please use CapsuleCast.")]
        public static int CapsuleCastNonAlloc(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, RaycastHit2D[] results) => default;
        [Obsolete("CapsuleCastNonAlloc has been deprecated. Please use CapsuleCast.")]
        public static int CapsuleCastNonAlloc(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, RaycastHit2D[] results, float distance) => default;
        [Obsolete("CapsuleCastNonAlloc has been deprecated. Please use CapsuleCast.")]
        public static int CapsuleCastNonAlloc(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask) => default;
        [Obsolete("CapsuleCastNonAlloc has been deprecated. Please use CapsuleCast.")]
        public static int CapsuleCastNonAlloc(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth) => default;
        [Obsolete("CapsuleCastNonAlloc has been deprecated. Please use CapsuleCast.")]
        public static int CapsuleCastNonAlloc(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction) => default;
        public static RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance) => default;
        public static RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static int CircleCast(Vector2 origin, float radius, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public static int CircleCast(Vector2 origin, float radius, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public static int CircleCast(Vector2 origin, float radius, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public static RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction) => default;
        public static RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance) => default;
        public static RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("CircleCastNonAlloc has been deprecated. Please use CircleCast instead.")]
        public static int CircleCastNonAlloc(Vector2 origin, float radius, Vector2 direction, RaycastHit2D[] results) => default;
        [Obsolete("CircleCastNonAlloc has been deprecated. Please use CircleCast instead.")]
        public static int CircleCastNonAlloc(Vector2 origin, float radius, Vector2 direction, RaycastHit2D[] results, float distance) => default;
        [Obsolete("CircleCastNonAlloc has been deprecated. Please use CircleCast instead.")]
        public static int CircleCastNonAlloc(Vector2 origin, float radius, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask) => default;
        [Obsolete("CircleCastNonAlloc has been deprecated. Please use CircleCast instead.")]
        public static int CircleCastNonAlloc(Vector2 origin, float radius, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth) => default;
        [Obsolete("CircleCastNonAlloc has been deprecated. Please use CircleCast instead.")]
        public static int CircleCastNonAlloc(Vector2 origin, float radius, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static Vector2 ClosestPoint(Vector2 position, Collider2D collider) => default;
        public static Vector2 ClosestPoint(Vector2 position, Rigidbody2D rigidbody) => default;
        public const int DefaultRaycastLayers = -5;
        public static ColliderDistance2D Distance(Collider2D colliderA, Collider2D colliderB) => default;
        public static ColliderDistance2D Distance(Collider2D colliderA, Vector2 positionA, float angleA, Collider2D colliderB, Vector2 positionB, float angleB) => default;
        public static int GetContacts(Collider2D collider, Collider2D[] colliders) => default;
        public static int GetContacts(Collider2D collider, ContactFilter2D contactFilter, Collider2D[] colliders) => default;
        public static int GetContacts(Collider2D collider, ContactFilter2D contactFilter, ContactPoint2D[] contacts) => default;
        public static int GetContacts(Collider2D collider, ContactFilter2D contactFilter, List<Collider2D> colliders) => default;
        public static int GetContacts(Collider2D collider, ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => default;
        public static int GetContacts(Collider2D collider, ContactPoint2D[] contacts) => default;
        public static int GetContacts(Collider2D collider, List<Collider2D> colliders) => default;
        public static int GetContacts(Collider2D collider, List<ContactPoint2D> contacts) => default;
        public static int GetContacts(Collider2D collider1, Collider2D collider2, ContactFilter2D contactFilter, ContactPoint2D[] contacts) => default;
        public static int GetContacts(Collider2D collider1, Collider2D collider2, ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => default;
        public static int GetContacts(Rigidbody2D rigidbody, Collider2D[] colliders) => default;
        public static int GetContacts(Rigidbody2D rigidbody, ContactFilter2D contactFilter, Collider2D[] colliders) => default;
        public static int GetContacts(Rigidbody2D rigidbody, ContactFilter2D contactFilter, ContactPoint2D[] contacts) => default;
        public static int GetContacts(Rigidbody2D rigidbody, ContactFilter2D contactFilter, List<Collider2D> colliders) => default;
        public static int GetContacts(Rigidbody2D rigidbody, ContactFilter2D contactFilter, List<ContactPoint2D> contacts) => default;
        public static int GetContacts(Rigidbody2D rigidbody, ContactPoint2D[] contacts) => default;
        public static int GetContacts(Rigidbody2D rigidbody, List<Collider2D> colliders) => default;
        public static int GetContacts(Rigidbody2D rigidbody, List<ContactPoint2D> contacts) => default;
        public static bool GetIgnoreCollision(Collider2D collider1, Collider2D collider2) => default;
        public static bool GetIgnoreLayerCollision(int layer1, int layer2) => default;
        public static int GetLayerCollisionMask(int layer) => default;
        public static RaycastHit2D GetRayIntersection(Ray ray) => default;
        public static RaycastHit2D GetRayIntersection(Ray ray, float distance) => default;
        public static RaycastHit2D GetRayIntersection(Ray ray, float distance, int layerMask = -5) => default;
        public static int GetRayIntersection(Ray ray, float distance, List<RaycastHit2D> results, int layerMask = -5) => default;
        public static RaycastHit2D[] GetRayIntersectionAll(Ray ray) => default;
        public static RaycastHit2D[] GetRayIntersectionAll(Ray ray, float distance) => default;
        public static RaycastHit2D[] GetRayIntersectionAll(Ray ray, float distance, int layerMask = -5) => default;
        [Obsolete("GetRayIntersectionNonAlloc is deprecated. Please use GetRayIntersection.")]
        public static int GetRayIntersectionNonAlloc(Ray ray, RaycastHit2D[] results) => default;
        [Obsolete("GetRayIntersectionNonAlloc is deprecated. Please use GetRayIntersection.")]
        public static int GetRayIntersectionNonAlloc(Ray ray, RaycastHit2D[] results, float distance) => default;
        public static int GetRayIntersectionNonAlloc(Ray ray, RaycastHit2D[] results, float distance, int layerMask = -5) => default;
        public static void IgnoreCollision(Collider2D collider1, Collider2D collider2) { }
        public static void IgnoreCollision(Collider2D collider1, Collider2D collider2, bool ignore) { }
        public static void IgnoreLayerCollision(int layer1, int layer2) { }
        public static void IgnoreLayerCollision(int layer1, int layer2, bool ignore) { }
        public const int IgnoreRaycastLayer = 4;
        public static bool IsTouching(Collider2D collider, ContactFilter2D contactFilter) => default;
        public static bool IsTouching(Collider2D collider1, Collider2D collider2) => default;
        public static bool IsTouching(Collider2D collider1, Collider2D collider2, ContactFilter2D contactFilter) => default;
        public static bool IsTouchingLayers(Collider2D collider) => default;
        public static bool IsTouchingLayers(Collider2D collider, int layerMask) => default;
        public static RaycastHit2D Linecast(Vector2 start, Vector2 end) => default;
        public static RaycastHit2D Linecast(Vector2 start, Vector2 end, int layerMask) => default;
        public static RaycastHit2D Linecast(Vector2 start, Vector2 end, int layerMask, float minDepth) => default;
        public static RaycastHit2D Linecast(Vector2 start, Vector2 end, int layerMask, float minDepth, float maxDepth) => default;
        public static int Linecast(Vector2 start, Vector2 end, ContactFilter2D contactFilter, List<RaycastHit2D> results) => default;
        public static int Linecast(Vector2 start, Vector2 end, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public static RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end) => default;
        public static RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end, int layerMask) => default;
        public static RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end, int layerMask, float minDepth) => default;
        public static RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("LinecastNonAlloc has neen deprecated. Please use Linecast.")]
        public static int LinecastNonAlloc(Vector2 start, Vector2 end, RaycastHit2D[] results) => default;
        [Obsolete("LinecastNonAlloc has been deprecated. Please use Linecast.")]
        public static int LinecastNonAlloc(Vector2 start, Vector2 end, RaycastHit2D[] results, int layerMask) => default;
        [Obsolete("LinecastNonAlloc has been deprecated. Please use Linecast.")]
        public static int LinecastNonAlloc(Vector2 start, Vector2 end, RaycastHit2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("LinecastNonAlloc has been deprecated. Please use Linecast.")]
        public static int LinecastNonAlloc(Vector2 start, Vector2 end, RaycastHit2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public const int MaxPolygonShapeVertices = 8;
        public static Collider2D OverlapArea(Vector2 pointA, Vector2 pointB) => default;
        public static Collider2D OverlapArea(Vector2 pointA, Vector2 pointB, int layerMask) => default;
        public static Collider2D OverlapArea(Vector2 pointA, Vector2 pointB, int layerMask, float minDepth) => default;
        public static Collider2D OverlapArea(Vector2 pointA, Vector2 pointB, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapArea(Vector2 pointA, Vector2 pointB, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapArea(Vector2 pointA, Vector2 pointB, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB) => default;
        public static Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB, int layerMask) => default;
        public static Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB, int layerMask, float minDepth) => default;
        public static Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("OverlapAreaNonAlloc has been deprecated. Please use OverlapArea.")]
        public static int OverlapAreaNonAlloc(Vector2 pointA, Vector2 pointB, Collider2D[] results) => default;
        [Obsolete("OverlapAreaNonAlloc has been deprecated. Please use OverlapArea.")]
        public static int OverlapAreaNonAlloc(Vector2 pointA, Vector2 pointB, Collider2D[] results, int layerMask) => default;
        [Obsolete("OverlapAreaNonAlloc has been deprecated. Please use OverlapArea.")]
        public static int OverlapAreaNonAlloc(Vector2 pointA, Vector2 pointB, Collider2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("OverlapAreaNonAlloc has been deprecated. Please use OverlapArea.")]
        public static int OverlapAreaNonAlloc(Vector2 pointA, Vector2 pointB, Collider2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public static Collider2D OverlapBox(Vector2 point, Vector2 size, float angle) => default;
        public static Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask) => default;
        public static Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask, float minDepth) => default;
        public static Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapBox(Vector2 point, Vector2 size, float angle, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapBox(Vector2 point, Vector2 size, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle) => default;
        public static Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask) => default;
        public static Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask, float minDepth) => default;
        public static Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("OverlapBoxNonAlloc has been deprecated. Please use OverlapBox.")]
        public static int OverlapBoxNonAlloc(Vector2 point, Vector2 size, float angle, Collider2D[] results) => default;
        [Obsolete("OverlapBoxNonAlloc has been deprecated. Please use OverlapBox.")]
        public static int OverlapBoxNonAlloc(Vector2 point, Vector2 size, float angle, Collider2D[] results, int layerMask) => default;
        [Obsolete("OverlapBoxNonAlloc has been deprecated. Please use OverlapBox.")]
        public static int OverlapBoxNonAlloc(Vector2 point, Vector2 size, float angle, Collider2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("OverlapBoxNonAlloc has been deprecated. Please use OverlapBox.")]
        public static int OverlapBoxNonAlloc(Vector2 point, Vector2 size, float angle, Collider2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public static Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle) => default;
        public static Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask) => default;
        public static Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask, float minDepth) => default;
        public static Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle) => default;
        public static Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask) => default;
        public static Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask, float minDepth) => default;
        public static Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("OverlapCapsuleNonAlloc has been deprecated. Please use OverlapCapsule.")]
        public static int OverlapCapsuleNonAlloc(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, Collider2D[] results) => default;
        [Obsolete("OverlapCapsuleNonAlloc has been deprecated. Please use OverlapCapsule.")]
        public static int OverlapCapsuleNonAlloc(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, Collider2D[] results, int layerMask) => default;
        [Obsolete("OverlapCapsuleNonAlloc has been deprecated. Please use OverlapCapsule.")]
        public static int OverlapCapsuleNonAlloc(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, Collider2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("OverlapCapsuleNonAlloc has been deprecated. Please use OverlapCapsule.")]
        public static int OverlapCapsuleNonAlloc(Vector2 point, Vector2 size, CapsuleDirection2D direction, float angle, Collider2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public static Collider2D OverlapCircle(Vector2 point, float radius) => default;
        public static Collider2D OverlapCircle(Vector2 point, float radius, int layerMask) => default;
        public static Collider2D OverlapCircle(Vector2 point, float radius, int layerMask, float minDepth) => default;
        public static Collider2D OverlapCircle(Vector2 point, float radius, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapCircle(Vector2 point, float radius, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapCircle(Vector2 point, float radius, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static Collider2D[] OverlapCircleAll(Vector2 point, float radius) => default;
        public static Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask) => default;
        public static Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask, float minDepth) => default;
        public static Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("OverlapCircleNonAlloc has been deprecated. Please use OverlapCircle.")]
        public static int OverlapCircleNonAlloc(Vector2 point, float radius, Collider2D[] results) => default;
        [Obsolete("OverlapCircleNonAlloc has been deprecated. Please use OverlapCircle.")]
        public static int OverlapCircleNonAlloc(Vector2 point, float radius, Collider2D[] results, int layerMask) => default;
        [Obsolete("OverlapCircleNonAlloc has been deprecated. Please use OverlapCircle.")]
        public static int OverlapCircleNonAlloc(Vector2 point, float radius, Collider2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("OverlapCircleNonAlloc has been deprecated. Please use OverlapCircle.")]
        public static int OverlapCircleNonAlloc(Vector2 point, float radius, Collider2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapCollider(Collider2D collider, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapCollider(Collider2D collider, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static int OverlapCollider(Collider2D collider, List<Collider2D> results) => default;
        public static Collider2D OverlapPoint(Vector2 point) => default;
        public static Collider2D OverlapPoint(Vector2 point, int layerMask) => default;
        public static Collider2D OverlapPoint(Vector2 point, int layerMask, float minDepth) => default;
        public static Collider2D OverlapPoint(Vector2 point, int layerMask, float minDepth, float maxDepth) => default;
        public static int OverlapPoint(Vector2 point, ContactFilter2D contactFilter, Collider2D[] results) => default;
        public static int OverlapPoint(Vector2 point, ContactFilter2D contactFilter, List<Collider2D> results) => default;
        public static Collider2D[] OverlapPointAll(Vector2 point) => default;
        public static Collider2D[] OverlapPointAll(Vector2 point, int layerMask) => default;
        public static Collider2D[] OverlapPointAll(Vector2 point, int layerMask, float minDepth) => default;
        public static Collider2D[] OverlapPointAll(Vector2 point, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("OverlapPointNonAlloc has been deprecated. Please use OverlapPoint.")]
        public static int OverlapPointNonAlloc(Vector2 point, Collider2D[] results) => default;
        [Obsolete("OverlapPointNonAlloc has been deprecated. Please use OverlapPoint.")]
        public static int OverlapPointNonAlloc(Vector2 point, Collider2D[] results, int layerMask) => default;
        [Obsolete("OverlapPointNonAlloc has been deprecated. Please use OverlapPoint.")]
        public static int OverlapPointNonAlloc(Vector2 point, Collider2D[] results, int layerMask, float minDepth) => default;
        [Obsolete("OverlapPointNonAlloc has been deprecated. Please use OverlapPoint.")]
        public static int OverlapPointNonAlloc(Vector2 point, Collider2D[] results, int layerMask, float minDepth, float maxDepth) => default;
        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction) => default;
        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance) => default;
        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static int Raycast(Vector2 origin, Vector2 direction, ContactFilter2D contactFilter, List<RaycastHit2D> results, float distance = float.PositiveInfinity) => default;
        public static int Raycast(Vector2 origin, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results) => default;
        public static int Raycast(Vector2 origin, Vector2 direction, ContactFilter2D contactFilter, RaycastHit2D[] results, float distance) => default;
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction) => default;
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance) => default;
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance, int layerMask) => default;
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance, int layerMask, float minDepth) => default;
        public static RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance, int layerMask, float minDepth, float maxDepth) => default;
        [Obsolete("RaycastNonAlloc has been deprecated. Please use Raycast.")]
        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results) => default;
        [Obsolete("RaycastNonAlloc has been deprecated. Please use Raycast.")]
        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results, float distance) => default;
        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask) => default;
        [Obsolete("RaycastNonAlloc has been deprecated. Please use Raycast.")]
        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth) => default;
        [Obsolete("RaycastNonAlloc has been deprecated. Please use Raycast.")]
        public static int RaycastNonAlloc(Vector2 origin, Vector2 direction, RaycastHit2D[] results, float distance, int layerMask, float minDepth, float maxDepth) => default;
        public static void SetLayerCollisionMask(int layer, int layerMask) { }
        public static bool Simulate(float deltaTime) => default;
        public static bool Simulate(float deltaTime, int simulationLayers = -1) => default;
        public static void SyncTransforms() { }
        public static float angularSleepTolerance { get => default; set { } }
        [Obsolete("Physics2D.autoSyncTransforms has been deprecated please use Physics2D.SyncTransforms instead to manually sync physics transforms when required.")]
        public static bool autoSyncTransforms { get => default; set { } }
        public static float baumgarteScale { get => default; set { } }
        public static float baumgarteTOIScale { get => default; set { } }
        public static float bounceThreshold { get => default; set { } }
        public static bool callbacksOnDisable { get => default; set { } }
        public static float contactThreshold { get => default; set { } }
        public static float defaultContactOffset { get => default; set { } }
        public static Vector2 gravity { get => default; set { } }
        public static float linearSleepTolerance { get => default; set { } }
        public static float maxAngularCorrection { get => default; set { } }
        public static float maxLinearCorrection { get => default; set { } }
        public static float maxRotationSpeed { get => default; set { } }
        public static int maxSubStepCount { get => default; set { } }
        public static float maxTranslationSpeed { get => default; set { } }
        public static float minSubStepFPS { get => default; set { } }
        public static int positionIterations { get => default; set { } }
        public static bool queriesHitTriggers { get => default; set { } }
        public static bool queriesStartInColliders { get => default; set { } }
        public static bool reuseCollisionCallbacks { get => default; set { } }
        public static LayerMask simulationLayers { get => default; set { } }
        public static float timeToSleep { get => default; set { } }
        public static bool useSubStepContacts { get => default; set { } }
        public static bool useSubStepping { get => default; set { } }
        public static int velocityIterations { get => default; set { } }
    }

    public enum CapsuleDirection2D
    {
        Vertical = 0,
        Horizontal = 1,
    }

    public partial class BoxCollider2D : Collider2D
    {
        public BoxCollider2D() { }
        public bool autoTiling { get => default; set { } }
        public float edgeRadius { get => default; set { } }
        public Vector2 size { get => default; set { } }
    }

    public partial class Effector2D : Behaviour
    {
        public Effector2D() { }
        public int colliderMask { get => default; set { } }
        public bool useColliderMask { get => default; set { } }
    }

    public partial class CircleCollider2D : Collider2D
    {
        public float radius { get => default; set { } }
    }

    public partial class CapsuleCollider2D : Collider2D
    {
        public CapsuleDirection2D direction { get => default; set { } }
        public Vector2 size { get => default; set { } }
    }

    public partial class PolygonCollider2D : Collider2D
    {
        public bool autoTiling { get => default; set { } }
        public int pathCount { get => default; set { } }
        public Vector2[] points { get => default; set { } }
        public Vector2[] GetPath(int index) => default;
        public int GetTotalPointCount() => default;
        public void SetPath(int index, Vector2[] points) { }
        public void SetPath(int index, List<Vector2> points) { }
    }

    public partial class EdgeCollider2D : Collider2D
    {
        public int edgeCount { get => default; }
        public float edgeRadius { get => default; set { } }
        public int pointCount { get => default; }
        public Vector2[] points { get => default; set { } }
        public int GetPoints(List<Vector2> points) => default;
        public bool SetPoints(List<Vector2> points) => default;
        public void Reset() { }
    }

    public partial class CompositeCollider2D : Collider2D { }
    public partial class CustomCollider2D : Collider2D { }

    public partial class PlatformEffector2D : Effector2D
    {
        public PlatformEffector2D() { }
        public float rotationalOffset { get => default; set { } }
        public float sideArc { get => default; set { } }
        public float surfaceArc { get => default; set { } }
        public bool useOneWay { get => default; set { } }
        public bool useOneWayGrouping { get => default; set { } }
        public bool useSideBounce { get => default; set { } }
        public bool useSideFriction { get => default; set { } }
    }
}
