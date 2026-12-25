using System.Collections.Generic;
using UnityEngine;

namespace Yard2D
{
    // Caster2D's twin, on a body UnityOnlyPhysics keeps Unity's: plain C#, which Unity runs, asking the same on the same
    // fixed step through Unity's own Rigidbody2D and Collider2D.
    public class Casting2D : MonoBehaviour
    {
        public int steps;
        public int casts, siblings, left, bodyCasts, listedCasts, rays, wet, knobRays, down, fitted;
        public float castDistance, castFraction, siblingDistance, bodyFirst, bodyLast, listedFirst, listedLast, rayDistance, rayFraction, wetDistance,
            wetFraction, knobDistance;
        public Vector2 castPoint, castNormal, castCentroid, rayPoint, rayNormal;
        public bool knobFirst, boxMet, triggerFirst;

        void FixedUpdate()
        {
            steps += 1;
            if (steps != 3)
                return;
            var rb = GetComponent<Rigidbody2D>();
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
