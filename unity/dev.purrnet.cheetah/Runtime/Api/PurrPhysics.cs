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
    public static class PurrPhysics
    {
        public static bool Rewind(out PurrPhysicsScene scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics.Rewind");
        }

        public static bool Rewind(ViewTime time, out PurrPhysicsScene scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics.Rewind");
        }
    }

    public struct PurrPhysicsScene
    {
        static T Sim<T>(string name) { throw PlainCSharp.Simulated("PurrPhysicsScene." + name); }

        public bool Raycast(Vector3 origin, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Raycast");
        public bool Raycast(Vector3 origin, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Raycast"); }
        public bool Raycast(Ray ray, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Raycast");
        public bool Raycast(Ray ray, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Raycast"); }

        public RaycastHit[] RaycastAll(Vector3 origin, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("RaycastAll");
        public RaycastHit[] RaycastAll(Ray ray, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("RaycastAll");

        public bool Linecast(Vector3 start, Vector3 end, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("Linecast");
        public bool Linecast(Vector3 start, Vector3 end, out RaycastHit hitInfo, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("Linecast"); }

        public bool SphereCast(Vector3 origin, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("SphereCast"); }
        public bool SphereCast(Ray ray, float radius, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("SphereCast");
        public bool SphereCast(Ray ray, float radius, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("SphereCast"); }

        public RaycastHit[] SphereCastAll(Vector3 origin, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("SphereCastAll");
        public RaycastHit[] SphereCastAll(Ray ray, float radius, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("SphereCastAll");

        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction) => Sim<bool>("BoxCast");
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("BoxCast");
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo) { hitInfo = default; return Sim<bool>("BoxCast"); }
        public bool BoxCast(Vector3 center, Vector3 halfExtents, Vector3 direction, out RaycastHit hitInfo, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("BoxCast"); }
        public RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction) => Sim<RaycastHit[]>("BoxCastAll");
        public RaycastHit[] BoxCastAll(Vector3 center, Vector3 halfExtents, Vector3 direction, Quaternion orientation, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("BoxCastAll");

        public bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CapsuleCast");
        public bool CapsuleCast(Vector3 point1, Vector3 point2, float radius, Vector3 direction, out RaycastHit hitInfo, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) { hitInfo = default; return Sim<bool>("CapsuleCast"); }
        public RaycastHit[] CapsuleCastAll(Vector3 point1, Vector3 point2, float radius, Vector3 direction, float maxDistance = Mathf.Infinity, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<RaycastHit[]>("CapsuleCastAll");

        public Collider[] OverlapSphere(Vector3 position, float radius, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapSphere");
        public bool CheckSphere(Vector3 position, float radius, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckSphere");

        public Collider[] OverlapBox(Vector3 center, Vector3 halfExtents) => Sim<Collider[]>("OverlapBox");
        public Collider[] OverlapBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapBox");
        public bool CheckBox(Vector3 center, Vector3 halfExtents) => Sim<bool>("CheckBox");
        public bool CheckBox(Vector3 center, Vector3 halfExtents, Quaternion orientation, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckBox");

        public Collider[] OverlapCapsule(Vector3 point0, Vector3 point1, float radius, int layerMask = Physics.AllLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<Collider[]>("OverlapCapsule");
        public bool CheckCapsule(Vector3 start, Vector3 end, float radius, int layerMask = Physics.DefaultRaycastLayers, QueryTriggerInteraction queryTriggerInteraction = QueryTriggerInteraction.UseGlobal) => Sim<bool>("CheckCapsule");
    }
}
#endif
