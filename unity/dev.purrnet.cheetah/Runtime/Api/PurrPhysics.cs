// Lag-compensated 3D physics queries in simulated C# (Box3D.Physics.Rewind / Box3D.Query):
//
//   [assembly: Settings(maxRewind = 0.25f)]
//   ...
//   if (!PurrPhysics.Rewind(out var world)) return;
//   if (world.Raycast(origin, direction, out var hit, 100f, targetMask)) { ... }
//
// `PurrPhysics.Rewind(out var world)` uses the owning player's engine-stamped, server-validated ViewTime;
// `PurrPhysics.Rewind(controls.viewTime, out var world)` takes an explicit ViewTime from a custom IInput.
// Bodies opt into collider history via `PurrRigidbody.rewind` or `PurrCharacterController.rewind`.

#if PURR_UNITY_PHYSICS
using UnityEngine;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// Checks shots against where bodies were on the shooter's screen (lag compensation). Tick <c>rewind</c> on the
    /// bodies that can be hit, and set <c>maxRewind</c> in the settings.
    /// </summary>
    public static class PurrPhysics
    {
        /// <summary>
        /// The match's collision as the player who owns this object saw it. False if it can't go back that far.
        /// Simulated code only.
        /// </summary>
        public static bool Rewind(out PurrPhysicsScene scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics.Rewind");
        }

        /// <summary>
        /// The match's collision at the moment a player's screen showed, like a <see cref="ViewTime"/> kept in an
        /// input. False if it can't go back that far. Simulated code only.
        /// </summary>
        public static bool Rewind(ViewTime time, out PurrPhysicsScene scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics.Rewind");
        }
    }

    /// <summary>
    /// The bodies with <c>rewind</c> where they were at an earlier moment, from <see cref="PurrPhysics.Rewind(out
    /// PurrPhysicsScene)"/>. Its queries are those of Unity's <c>Physics</c>.
    /// </summary>
    public struct PurrPhysicsScene
    {
        static T Sim<T>(string name) { throw PlainCSharp.Simulated("PurrPhysicsScene." + name); }

        /// <summary>Whether a ray hits something, and what it hits first.</summary>
        public bool Raycast(Vector3 origin, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Raycast");

        /// <summary>Whether a ray hits something, and what it hits first.</summary>
        public bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Raycast"); }

        /// <summary>Whether a ray hits something, and what it hits first.</summary>
        public bool Raycast(Ray ray, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Raycast");

        /// <summary>Whether a ray hits something, and what it hits first.</summary>
        public bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Raycast"); }

        /// <summary>Everything a ray goes through.</summary>
        public RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("RaycastAll");

        /// <summary>Everything a ray goes through.</summary>
        public RaycastHit[] RaycastAll(Ray ray, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("RaycastAll");

        /// <summary>Whether something is between two points, and what comes first.</summary>
        public bool Linecast(Vector3 start, Vector3 end, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Linecast");

        /// <summary>Whether something is between two points, and what comes first.</summary>
        public bool Linecast(Vector3 start, Vector3 end, out RaycastHit hitInfo, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Linecast"); }

        /// <summary>Whether a sphere moved along a line hits something, and what it hits first.</summary>
        public bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("SphereCast"); }

        /// <summary>Whether a sphere moved along a line hits something, and what it hits first.</summary>
        public bool SphereCast(Ray ray, float radius, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("SphereCast");

        /// <summary>Whether a sphere moved along a line hits something, and what it hits first.</summary>
        public bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("SphereCast"); }

        /// <summary>Everything a sphere moved along a line hits.</summary>
        public RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("SphereCastAll");

        /// <summary>Everything a sphere moved along a line hits.</summary>
        public RaycastHit[] SphereCastAll(Ray ray, float radius, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("SphereCastAll");

        /// <summary>Whether a box moved along a line hits something, and what it hits first.</summary>
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction) => Sim<bool>("BoxCast");

        /// <summary>Whether a box moved along a line hits something, and what it hits first.</summary>
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("BoxCast");

        /// <summary>Whether a box moved along a line hits something, and what it hits first.</summary>
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return Sim<bool>("BoxCast"); }

        /// <summary>Whether a box moved along a line hits something, and what it hits first.</summary>
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("BoxCast"); }

        /// <summary>Everything a box moved along a line hits.</summary>
        public RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction) => Sim<RaycastHit[]>("BoxCastAll");

        /// <summary>Everything a box moved along a line hits.</summary>
        public RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("BoxCastAll");

        /// <summary>Whether a capsule moved along a line hits something, and what it hits first.</summary>
        public bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CapsuleCast");

        /// <summary>Whether a capsule moved along a line hits something, and what it hits first.</summary>
        public bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("CapsuleCast"); }

        /// <summary>Everything a capsule moved along a line hits.</summary>
        public RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("CapsuleCastAll");

        /// <summary>Every collider that touches a sphere.</summary>
        public Collider[] OverlapSphere(Vector3 position, float radius, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapSphere");

        /// <summary>Whether any collider touches a sphere.</summary>
        public bool CheckSphere(Vector3 position, float radius, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckSphere");

        /// <summary>Every collider that touches a box. Give it half the box's size.</summary>
        public Collider[] OverlapBox(Vector3 center, Vector3 halfExtents) => Sim<Collider[]>("OverlapBox");

        /// <summary>Every collider that touches a box. Give it half the box's size.</summary>
        public Collider[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapBox");

        /// <summary>Whether any collider touches a box. Give it half the box's size.</summary>
        public bool CheckBox(Vector3 center, Vector3 halfExtents) => Sim<bool>("CheckBox");

        /// <summary>Whether any collider touches a box. Give it half the box's size.</summary>
        public bool CheckBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckBox");

        /// <summary>Every collider that touches a capsule. The two points are the middles of its round ends.</summary>
        public Collider[] OverlapCapsule(Vector3 point0, Vector3 point1, float radius, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapCapsule");

        /// <summary>Whether any collider touches a capsule. The two points are the middles of its round ends.</summary>
        public bool CheckCapsule(Vector3 start, Vector3 end, float radius, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckCapsule");
    }
}
#endif
