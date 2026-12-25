// A body whose mass is its collider's (Use Auto Mass): a box of density 2 weighs 2, in its first tick, before Box2D has
// it, and after; a mass set from code changes nothing, as in Unity, and an inertia set is kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Auto2D : SimulatedIdentity
{
    public int ticks;
    public float firstMass, laterMass, laterInertia;

    [Simulate]
    void FixedUpdate()
    {
        var rb = GetComponent<PurrRigidbody2D>();
        ticks += 1;
        if (ticks == 1)
            firstMass = rb.mass;
        if (ticks == 2)
        {
            rb.mass = 99;
            rb.inertia = 3;
        }
        if (ticks == 3)
        {
            laterMass = rb.mass;
            laterInertia = rb.inertia;
        }
    }
}
