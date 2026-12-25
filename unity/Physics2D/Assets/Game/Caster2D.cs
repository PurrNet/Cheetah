using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

namespace Yard2D
{
    // A kinematic body held still with a box a meter across 0.3 over it and a child's circle half a meter across at
    // (2, 0.3), before a trigger 0.2 wide at 3.5, a wall 0.2 wide on Ignore Raycast (2) at 4, water 0.1 wide on Water (4)
    // at 4.2 and a wall a meter wide at 5, asking on its 3rd tick the casts of its own shape
    // (Cast of its Collider2D and its PurrRigidbody2D, Raycast of its Collider2D and of the circle a ray finds). What each says
    // is kept, the points from the body's position, for plain C# to read. Its twin that UnityOnlyPhysics keeps Unity's
    // asks the same in plain C# (Casting2D).
    public class Caster2D : SimulatedIdentity
    {
        public int ticks;
        public int casts, siblings, left, bodyCasts, listedCasts, rays, wet, knobRays, down, fitted;
        public float castDistance, castFraction, siblingDistance, bodyFirst, bodyLast, listedFirst, listedLast, rayDistance, rayFraction, wetDistance,
            wetFraction, knobDistance;
        public Vector2 castPoint, castNormal, castCentroid, rayPoint, rayNormal;
        public bool knobFirst, boxMet, triggerFirst;

        [Simulate]
        void FixedUpdate()
        {
            ticks += 1;
            if (ticks != 3)
                return;
            var rb = GetComponent<PurrRigidbody2D>();
            var box = GetComponent<Collider2D>();
            var p = rb.position;
            var hits = new RaycastHit2D[8];
            casts = box.Cast(Vector2.right, hits, 10);
            castDistance = hits[0].distance;
            castFraction = hits[0].fraction;
            castPoint = hits[0].point - p;
            castNormal = hits[0].normal;
            castCentroid = hits[0].centroid - p;
            triggerFirst = hits[0].collider != box && hits[0].transform != transform;
            siblings = box.Cast(Vector2.right, hits, 10, false);
            siblingDistance = hits[0].distance;
            left = box.Cast(Vector2.left, hits, 10);
            bodyCasts = rb.Cast(Vector2.right, hits, 10);
            bodyFirst = hits[0].distance;
            bodyLast = hits[bodyCasts - 1].distance;
            var listed = new List<RaycastHit2D>();
            listedCasts = box.Cast(ignoreSiblingColliders: false, results: listed, direction: Vector2.right);
            listedFirst = listed[0].distance;
            listedLast = listed[listed.Count - 1].fraction;
            rays = box.Raycast(Vector2.right, hits, 10);
            rayDistance = hits[0].distance;
            rayFraction = hits[0].fraction;
            rayPoint = hits[0].point - p;
            rayNormal = hits[0].normal;
            var knob = hits[0].collider;
            knobFirst = hits[0].transform == transform && knob != box;
            wet = box.Raycast(Vector2.right, hits, Mathf.Infinity, 1 << 4);
            wetDistance = hits[0].distance;
            wetFraction = hits[0].fraction;
            knobRays = knob.Raycast(Vector2.left, hits, 10);
            knobDistance = hits[0].distance;
            boxMet = hits[0].collider == box;
            down = box.Raycast(Vector2.down, hits, 10);
            var one = new RaycastHit2D[1];
            fitted = box.Cast(Vector2.right, one, 10);
        }
    }
}
