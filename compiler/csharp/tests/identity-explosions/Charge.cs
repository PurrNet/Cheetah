// The corpus's barrel (Racing/ExplosiveBarrel.cs), its blast alone: on its twentieth tick a method of its own pushes
// every body in reach with the four-argument AddExplosionForce, whose mode is ForceMode.Force (700 at (100, 0, 0),
// reaching 6 m, seen 1.5 m lower), from fields the Inspector would show.

using PurrNet.Cheetah;
using UnityEngine;

public class Charge : SimulatedIdentity
{
    public float radius = 6f;
    public float force = 700f;
    public float upwards = 1.5f;
    public int ticks;

    [Simulate]
    void Fuse()
    {
        ticks += 1;
        if (ticks == 20)
            Explode();
    }

    void Explode()
    {
        Vector3 at = new Vector3(100, 0, 0);
        Collider[] hits = Physics.OverlapSphere(at, radius);
        foreach (Collider hit in hits)
        {
            PurrRigidbody body = hit.GetComponent<PurrRigidbody>();
            if (body != null)
                body.AddExplosionForce(force, at, radius, upwards);
        }
    }
}
