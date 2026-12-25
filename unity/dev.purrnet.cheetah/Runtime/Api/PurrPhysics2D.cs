// Lag-compensated 2D physics queries in simulated C# (Box2D.Physics.Rewind / Box2D.Query):
//
//   [assembly: Settings(maxRewind = 0.25f)]
//   ...
//   if (!PurrPhysics2D.Rewind(out var world)) return;
//   var hit = world.Raycast(origin, direction, 100f, targetMask);
//
// `PurrPhysics2D.Rewind(out var world)` uses the owning player's engine-stamped, server-validated ViewTime;
// `PurrPhysics2D.Rewind(controls.viewTime, out var world)` takes an explicit ViewTime from a custom IInput.
// Bodies opt into collider history via `PurrRigidbody2D.rewind`.

#if PURR_UNITY_PHYSICS2D
using UnityEngine;

namespace PurrNet.Cheetah
{
    public static class PurrPhysics2D
    {
        public static bool Rewind(out PurrPhysicsScene2D scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics2D.Rewind");
        }

        public static bool Rewind(ViewTime time, out PurrPhysicsScene2D scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics2D.Rewind");
        }
    }

    public struct PurrPhysicsScene2D
    {
        static T Sim<T>(string name) { throw PlainCSharp.Simulated("PurrPhysicsScene2D." + name); }

        public RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("Raycast");
        public RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("RaycastAll");

        public RaycastHit2D Linecast(Vector2 start, Vector2 end, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("Linecast");
        public RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("LinecastAll");

        public RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("CircleCast");
        public RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("CircleCastAll");

        public RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("BoxCast");
        public RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("BoxCastAll");

        public RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("CapsuleCast");
        public RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("CapsuleCastAll");

        public Collider2D OverlapPoint(Vector2 point, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapPoint");
        public Collider2D[] OverlapPointAll(Vector2 point, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapPointAll");

        public Collider2D OverlapCircle(Vector2 point, float radius, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapCircle");
        public Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapCircleAll");

        public Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapBox");
        public Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapBoxAll");

        public Collider2D OverlapArea(Vector2 pointA, Vector2 pointB, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapArea");
        public Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapAreaAll");

        public Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapCapsule");
        public Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapCapsuleAll");
    }
}
#endif
