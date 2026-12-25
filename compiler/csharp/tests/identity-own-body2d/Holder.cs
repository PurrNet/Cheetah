// Whether the object has a PurrRigidbody2D of its own, asked by its class. A collider with none is in the match on a Body
// all the same, which is no PurrRigidbody2D: each of these is false there, as Unity's is, and true of a Static one.

using PurrNet.Cheetah;
using UnityEngine;

public class Holder : SimulatedIdentity
{
    public int first, held, alone, both, ticks;
    public bool has, lacks, kept;
    public float drag;

    // At a method's top: the objects it runs for
    [Simulate]
    void First()
    {
        if (!TryGetComponent(out PurrRigidbody2D rb))
            return;
        first++;
        drag = rb.linearDamping;
    }

    [Simulate]
    void Held()
    {
        if (!HasComponent<PurrRigidbody2D>())
            return;
        held++;
    }

    [Simulate]
    void Alone()
    {
        if (HasComponent<PurrRigidbody2D>())
            return;
        alone++;
    }

    [Simulate]
    void Both()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        if (rb == null || !HasComponent<Marked>())
            return;
        both++;
        rb.gravityScale = 0;
    }

    // Further down one
    [Simulate]
    void Asked()
    {
        ticks++;
        has = GetComponent<PurrRigidbody2D>() != null; // expect: PCS0901
        lacks = !HasComponent<PurrRigidbody2D>(); // expect: PCS0901
    }

    [Simulate]
    void Pushed()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody2D rb)) // expect: PCS0901
            rb.linearVelocity = Vector2.up;
    }

    [Simulate]
    void Looked()
    {
        ticks++;
        var rb = GetComponent<PurrRigidbody2D>(); // expect: PCS0901
        kept = rb != null && rb.linearDamping > 0;
    }
}
