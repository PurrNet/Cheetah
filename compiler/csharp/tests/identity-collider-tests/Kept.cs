using PurrNet.Cheetah;
using UnityEngine;

public class Kept : SimulatedIdentity
{
    public int count;
    Collider ground;
    Collider2D ground2D;
    PurrHingeJoint hinge;
    PurrDistanceJoint2D rope;

    [Simulate]
    void Look()
    {
        if (Physics.Raycast(transform.position, Vector3.down, out var hit, 2f)) ground = hit.collider;
        ground2D = Physics2D.OverlapCircle(transform.position, 0.2f);
    }

    [Simulate]
    void Ground() { if (ground is null) count += 1; }

    [Simulate]
    void Ground2D() { if (ground2D is not null) count += 1; }

    [Simulate]
    void Hinge() { if (hinge) count += 1; }

    [Simulate]
    void NoHinge() { if (hinge is null) count += 1; }

    [Simulate]
    void Rope() { if (rope != null) count += 1; }

    [Simulate]
    void NoRope() { bool cut = !rope; count += cut ? 1 : 0; }

    [Simulate]
    void Both() { count += hinge is not null && rope is not null ? 1 : 0; }
}
