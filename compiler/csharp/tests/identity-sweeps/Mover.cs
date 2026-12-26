// Unity's sweeps of a Rigidbody (SweepTest, SweepTestAll), asked of a kinematic body at the origin with a box a meter
// across and a second, a part of it, 2 meters over it and 1 along x; along x a trigger, a wall on a layer it doesn't
// collide with, and a wall both boxes meet (Rules.cs). As Unity's answers (measured): each box is
// swept and tells of its own hit, triggers are met unless Ignore, the Layer Collision Matrix says what is met, the
// distance is a maximum, and a `rb.position` set above the question counts. The body kept in a field, and the methods
// it calls, ask too; an argument may be named.

using PurrNet.Cheetah;
using UnityEngine;

public class Mover : SimulatedIdentity
{
    public int ticks;
    public bool met, solid, near, up, still;
    public float distance, solidDistance, movedDistance;
    public Vector3 point, normal;
    public int all, solids, firsts;
    public float allFirst, allLast;
    public bool wallHit, own;
    PurrRigidbody rb;

    [Simulate]
    void Ask()
    {
        ticks += 1;
        if (ticks != 2)
            return;
        rb = GetComponent<PurrRigidbody>();
        met = rb.SweepTest(Vector3.right * 3, out RaycastHit hit);
        distance = hit.distance;
        point = hit.point;
        normal = hit.normal;
        own = hit.transform == transform;
        solid = rb.SweepTest(Vector3.right, out hit, 20f, QueryTriggerInteraction.Ignore);
        solidDistance = hit.distance;
        wallHit = hit.transform.GetComponent<Wall>() != null;
        near = rb.SweepTest(maxDistance: 1f, direction: Vector3.right, hitInfo: out _);
        up = rb.SweepTest(Vector3.up, out _);
        still = rb.SweepTest(Vector3.zero, out _);
        var hits = rb.SweepTestAll(Vector3.right);
        all = hits.Length;
        allFirst = hits[0].distance;
        allLast = hits[hits.Length - 1].distance;
        solids = 0;
        foreach (var each in rb.SweepTestAll(Vector3.right, 20f, QueryTriggerInteraction.Ignore))
            solids++;
        firsts = rb.SweepTestAll(Vector3.right, 4f).Length;
        rb.position = new Vector3(0, 0, 0.25f) + Vector3.right;
        movedDistance = Reach(Vector3.right);
    }

    float Reach(Vector3 way) => GetComponent<PurrRigidbody>().SweepTest(way, out var hit, 20f, QueryTriggerInteraction.Ignore) ? hit.distance : -1;
}
