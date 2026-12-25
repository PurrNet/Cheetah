// Counts the scene's Rigidbodies each tick, as Unity's searches find them: scenery (the Updraft's trigger, a collider
// with no Rigidbody) is none; and where the first one is. It counts the ticks too, which the test goes by.

using PurrNet.Cheetah;
using UnityEngine;

public class Census : SimulatedIdentity
{
    public int ticks, bodies;
    public bool any;
    public Vector3 first;

    [Simulate]
    void Count()
    {
        ticks += 1;
        bodies = FindObjectsOfType<PurrRigidbody>().Length; // expect: PCS0933
        PurrRigidbody one = FindObjectOfType<PurrRigidbody>();
        any = one != null;
        if (any)
            first = one.position;
    }
}
