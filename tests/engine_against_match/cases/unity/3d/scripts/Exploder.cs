using PurrNet.Cheetah;
using UnityEngine;

// The explosion of Unity's own page of AddExplosionForce
public class Exploder : SimulatedIdentity
{
    public float radius = 5, power = 10, up;
    public int when = 10, ticks, met;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks != when) return;
        Vector3 explosionPos = transform.position;
        Collider[] colliders = Physics.OverlapSphere(explosionPos, radius);
        foreach (Collider hit in colliders)
        {
            PurrRigidbody rb = hit.GetComponent<PurrRigidbody>();
            if (rb == null) continue;
            met++;
            rb.AddExplosionForce(power, explosionPos, radius, up, ForceMode.Impulse);
        }
    }
}
