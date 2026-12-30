using PurrNet.Cheetah;
using UnityEngine;

// The forms that fill an array of its own
public class NonAllocAsker : SimulatedIdentity
{
    public int rays, overlaps;
    public float nearest;
    RaycastHit[] hits = new RaycastHit[3];
    Collider[] found = new Collider[3];

    [Simulate]
    void FixedUpdate()
    {
        rays = Physics.RaycastNonAlloc(transform.position, Vector3.right, hits, 100f);
        overlaps = Physics.OverlapSphereNonAlloc(Vector3.zero, 20, found);
        nearest = 1000;
        for (int i = 0; i < rays; i++) nearest = Mathf.Min(nearest, hits[i].distance);
    }
}
