// Unity's casts of a collider's own shape, asked of a box a meter across held still at (0, 0.3) on a body at the
// origin, with a circle half a meter across 2 to its right as a part of the body, on its second tick, of the world the
// first's step left; to their right a trigger, a wall on layer 2, water on layer 4 and a wall. As Unity's 2D answers
// (measured): a collider's Cast meets every layer and triggers, its body's other
// colliders passed over unless it says, 0.005 short of a face (Box2D's slop), and its point is the middle of where the
// faces meet, its centroid the body's place moved along; a body's Cast is every collider's; a collider's Raycast starts
// at the middle of its bounds and passes over itself alone; with no distance its fraction is the distance. An array is
// filled up to its length, a list made what was found, one kept in a field as one made there. An argument may be named,
// in any order.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Caster : SimulatedIdentity
{
    public int ticks;
    public int casts, siblings, left, bodyCasts, listedCasts, rays, wet, knobRays, down, fitted;
    public float castDistance, castFraction, siblingDistance, bodyFirst, bodyLast, listedFirst, listedLast, rayDistance, rayFraction, wetDistance, wetFraction, knobDistance;
    public Vector2 castPoint, castNormal, castCentroid, rayPoint, rayNormal;
    public bool knobFirst, boxMet, triggerFirst;
    public int kept;
    public float keptFirst;
    RaycastHit2D[] keep = new RaycastHit2D[2];

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 2)
            return;
        var rb = GetComponent<PurrRigidbody2D>();
        var box = GetComponent<Collider2D>();
        var hits = new RaycastHit2D[8];
        casts = box.Cast(Vector2.right, hits, 10);
        castDistance = hits[0].distance;
        castFraction = hits[0].fraction;
        castPoint = hits[0].point;
        castNormal = hits[0].normal;
        castCentroid = hits[0].centroid;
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
        rayPoint = hits[0].point;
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
        kept = rb.Cast(Vector2.right, keep, 10);
        keptFirst = keep[1].distance;
    }
}
