// Whether the object has a PurrRigidbody of its own, asked by its class. A collider with none, and a character, is in the
// match on a Body all the same, which is no PurrRigidbody: each of these is false there, as Unity's is.

using PurrNet.Cheetah;
using UnityEngine;

public class Holder : SimulatedIdentity
{
    public int first, held, alone, both, ticks;
    public bool has, lacks, kept;
    public float mass;

    // At a method's top: the objects it runs for
    [Simulate]
    void First()
    {
        if (!TryGetComponent(out PurrRigidbody rb))
            return;
        first++;
        mass = rb.mass;
    }

    [Simulate]
    void Held()
    {
        if (!HasComponent<PurrRigidbody>())
            return;
        held++;
    }

    [Simulate]
    void Alone()
    {
        if (HasComponent<PurrRigidbody>())
            return;
        alone++;
    }

    [Simulate]
    void Both()
    {
        var rb = GetComponent<PurrRigidbody>();
        if (rb == null || !HasComponent<Marked>())
            return;
        both++;
        rb.useGravity = false;
    }

    // Further down one
    [Simulate]
    void Asked()
    {
        ticks++;
        has = GetComponent<PurrRigidbody>() != null; // expect: PCS0901
        lacks = !HasComponent<PurrRigidbody>(); // expect: PCS0901
    }

    [Simulate]
    void Pushed()
    {
        ticks++;
        if (TryGetComponent(out PurrRigidbody rb)) // expect: PCS0901
            rb.linearVelocity = Vector3.up;
    }

    [Simulate]
    void Looked()
    {
        ticks++;
        var rb = GetComponent<PurrRigidbody>(); // expect: PCS0901
        kept = rb != null && rb.mass > 0;
    }
}
