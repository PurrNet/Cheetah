// A barrel that blows up on its tenth tick, as Unity's tutorials write one: every body in reach of the blast, found by
// an overlap, is pushed away from it with AddExplosionForce (10, at the origin, reaching 10 m, ForceMode.Impulse). What
// each collider's object has of a Rigidbody is another object's body, which the push changes through the World. How
// many it pushed is kept.

using PurrNet.Cheetah;
using UnityEngine;

public class Barrel : SimulatedIdentity
{
    public int ticks;
    public int pushed;

    [Simulate]
    void Fuse()
    {
        ticks += 1;
        if (ticks != 10)
            return;
        Vector3 at = Vector3.zero;
        Collider[] hits = Physics.OverlapSphere(at, 10);
        foreach (Collider hit in hits)
        {
            PurrRigidbody body = hit.GetComponent<PurrRigidbody>();
            if (body != null)
            {
                body.AddExplosionForce(10, at, 10, 0, ForceMode.Impulse);
                pushed += 1;
            }
        }
    }
}
