using PurrNet.Cheetah;
using UnityEngine;

public class Kept : SimulatedIdentity
{
    public int count;
    Collider ground;
    Collider2D ground2D;
    PurrHingeJoint hinge;
    PurrDistanceJoint2D rope;
    PlatformEffector2D plank;
    public PurrHingeJoint hingePrefab;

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

    [Simulate]
    void Any() { if (ground is { }) count += 1; }

    [Simulate]
    void None() { if (ground2D is not { }) count += 1; }

    [Simulate]
    void AnyHinge() { if (hinge is { }) count += 1; }

    [Simulate]
    void NoneGiven() { if (hinge == default || rope == default) count += 1; }

    [Simulate]
    void NoneOf() { if (ground == default(Collider) || default(PurrHingeJoint) != hinge) count += 1; }

    [Simulate]
    void Plank() { if (plank) count += 1; }

    [Simulate]
    void NoPlank() { if (plank == null) count += 1; }

    // A prefab is or isn't set, which asks nothing of the match
    [Simulate]
    void Prefab() { if (hingePrefab != null) count += 1; }

    [Simulate]
    void Make() { if (count == -1) Instantiate(hingePrefab); }

    // ...and a property that asks
    bool Grounded => ground is not null;
    bool Held => hinge != null;

    [Simulate]
    void Asks() { if (Grounded && !Held) count += 1; }

    // ...a Transform and a GameObject too
    public Transform seat;
    public GameObject prize;
    bool Seated => seat != default;
    bool Won => prize is { };

    [Simulate]
    void Sits() { if (Seated && !Won) count += 1; }
}
