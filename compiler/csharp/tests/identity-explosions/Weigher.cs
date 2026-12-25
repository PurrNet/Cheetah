// A box with a ball a meter across 2 m above it, one body, whose code reads where its weight is centered, as
// Box3D works it out of the two by their volumes, in its own frame and in the world, and the nearest point of its
// bounds to one 3 m along x and 0.2 up from it.

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher : SimulatedIdentity
{
    public Vector3 center, worldCenter, nearest;

    [Simulate]
    void Weigh()
    {
        var rb = GetComponent<PurrRigidbody>();
        center = rb.centerOfMass;
        worldCenter = rb.worldCenterOfMass;
        nearest = rb.ClosestPointOnBounds(rb.position + new Vector3(3, 0.2f, 0));
    }
}
