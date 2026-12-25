// The corpus's magnet (Racing/Magnet.cs), as a port makes it a simulated class: on its start it keeps every Rigidbody
// of the scene whose object has its tag, and each tick it pulls each one it keeps toward itself, the more the nearer,
// dropping one that's gone. (`kept`, how many of those it holds are there, is a chain over the list of bodies:
// linq-more's pin of `Where(b => b != null).Count()` over a `List<Entity<Box3D.Body>>`.)

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public class Magnet : SimulatedIdentity
{
    public float strength = 50f;
    public float range = 10f;
    public bool repel = false;
    public string affectedTag = "Metal";
    public int kept;

    private readonly List<PurrRigidbody> bodies = new List<PurrRigidbody>();

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        foreach (PurrRigidbody rb in FindObjectsOfType<PurrRigidbody>())
        {
            if (rb.CompareTag(affectedTag))
                bodies.Add(rb);
        }
    }

    [Simulate]
    void FixedUpdate()
    {
        kept = bodies.Where(b => b != null).Count();
        for (int i = bodies.Count - 1; i >= 0; i--)
        {
            PurrRigidbody rb = bodies[i];
            if (rb == null)
            {
                bodies.RemoveAt(i);
                continue;
            }

            Vector3 offset = transform.position - rb.position; // expect: PCS0902
            float sqrDist = offset.sqrMagnitude;
            if (sqrDist > range * range || sqrDist < 0.01f) continue;

            // inverse square falloff
            float magnitude = strength / sqrDist;
            Vector3 force = offset.normalized * magnitude;
            rb.AddForce(repel ? -force : force);
        }
    }
}
