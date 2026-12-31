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
    /// <summary>
    /// Checks 2D shots against where bodies were on the shooter's screen (lag compensation). Tick <c>rewind</c> on the
    /// bodies that can be hit, and set <c>maxRewind</c> in the settings.
    /// </summary>
    public static class PurrPhysics2D
    {
        /// <summary>
        /// The match's 2D collision as the player who owns this object saw it. False if it can't go back that far.
        /// Simulated code only.
        /// </summary>
        public static bool Rewind(out PurrPhysicsScene2D scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics2D.Rewind");
        }

        /// <summary>
        /// The match's 2D collision at the moment a player's screen showed, like a <see cref="ViewTime"/> kept in an
        /// input. False if it can't go back that far. Simulated code only.
        /// </summary>
        public static bool Rewind(ViewTime time, out PurrPhysicsScene2D scene)
        {
            scene = default;
            throw PlainCSharp.Simulated("PurrPhysics2D.Rewind");
        }
    }

    /// <summary>
    /// The 2D bodies with <c>rewind</c> where they were at an earlier moment, from <see cref="PurrPhysics2D.Rewind(out
    /// PurrPhysicsScene2D)"/>. Its queries are those of Unity's <c>Physics2D</c>.
    /// </summary>
    public struct PurrPhysicsScene2D
    {
        static T Sim<T>(string name) { throw PlainCSharp.Simulated("PurrPhysicsScene2D." + name); }

        /// <summary>The first thing a ray hits.</summary>
        public RaycastHit2D Raycast(Vector2 origin, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("Raycast");

        /// <summary>Everything a ray goes through.</summary>
        public RaycastHit2D[] RaycastAll(Vector2 origin, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("RaycastAll");

        /// <summary>The first thing between two points.</summary>
        public RaycastHit2D Linecast(Vector2 start, Vector2 end, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("Linecast");

        /// <summary>Everything between two points.</summary>
        public RaycastHit2D[] LinecastAll(Vector2 start, Vector2 end, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("LinecastAll");

        /// <summary>The first thing a circle moved along a line hits.</summary>
        public RaycastHit2D CircleCast(Vector2 origin, float radius, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("CircleCast");

        /// <summary>Everything a circle moved along a line hits.</summary>
        public RaycastHit2D[] CircleCastAll(Vector2 origin, float radius, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("CircleCastAll");

        /// <summary>The first thing a box moved along a line hits. The angle is in degrees.</summary>
        public RaycastHit2D BoxCast(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("BoxCast");

        /// <summary>Everything a box moved along a line hits. The angle is in degrees.</summary>
        public RaycastHit2D[] BoxCastAll(Vector2 origin, Vector2 size, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("BoxCastAll");

        /// <summary>The first thing a capsule moved along a line hits. The angle is in degrees.</summary>
        public RaycastHit2D CapsuleCast(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D>("CapsuleCast");

        /// <summary>Everything a capsule moved along a line hits. The angle is in degrees.</summary>
        public RaycastHit2D[] CapsuleCastAll(Vector2 origin, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, Vector2 direction, float distance = Mathf.Infinity, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<RaycastHit2D[]>("CapsuleCastAll");

        /// <summary>A collider at a point, or null.</summary>
        public Collider2D OverlapPoint(Vector2 point, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapPoint");

        /// <summary>Every collider at a point.</summary>
        public Collider2D[] OverlapPointAll(Vector2 point, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapPointAll");

        /// <summary>A collider that touches a circle, or null.</summary>
        public Collider2D OverlapCircle(Vector2 point, float radius, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapCircle");

        /// <summary>Every collider that touches a circle.</summary>
        public Collider2D[] OverlapCircleAll(Vector2 point, float radius, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapCircleAll");

        /// <summary>A collider that touches a box, or null. The angle is in degrees.</summary>
        public Collider2D OverlapBox(Vector2 point, Vector2 size, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapBox");

        /// <summary>Every collider that touches a box. The angle is in degrees.</summary>
        public Collider2D[] OverlapBoxAll(Vector2 point, Vector2 size, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapBoxAll");

        /// <summary>A collider that touches the rectangle between two corners, or null.</summary>
        public Collider2D OverlapArea(Vector2 pointA, Vector2 pointB, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapArea");

        /// <summary>Every collider that touches the rectangle between two corners.</summary>
        public Collider2D[] OverlapAreaAll(Vector2 pointA, Vector2 pointB, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapAreaAll");

        /// <summary>A collider that touches a capsule, or null. The angle is in degrees.</summary>
        public Collider2D OverlapCapsule(Vector2 point, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D>("OverlapCapsule");

        /// <summary>Every collider that touches a capsule. The angle is in degrees.</summary>
        public Collider2D[] OverlapCapsuleAll(Vector2 point, Vector2 size, CapsuleDirection2D capsuleDirection, float angle, int layerMask = Physics2D.DefaultRaycastLayers) => Sim<Collider2D[]>("OverlapCapsuleAll");
    }
}
#endif
