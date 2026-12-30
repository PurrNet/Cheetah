// A box with a ball a meter across 2 m above it, one body, whose code reads where its weight is centered, as
// Box3D works it out of the two by their volumes, in its own frame and in the world, and the nearest point of its
// bounds to one 3 m along x and 0.2 up from it. From its fourth tick it's kinematic and code turns it, and it reads where
// its weight is again, and how fast its own place and the one a meter up in its own frame go.

using PurrNet.Cheetah;
using UnityEngine;

public class Weigher : SimulatedIdentity
{
    public Vector3 center, worldCenter, nearest;
    public Vector3 heldCenter, heldWorldCenter, place, top;
    public int ticks;

    [Simulate]
    void Weigh()
    {
        var rb = GetComponent<PurrRigidbody>();
        ticks += 1;
        if (ticks == 4) rb.isKinematic = true;
        if (ticks >= 4)
        {
            heldCenter = rb.centerOfMass;
            heldWorldCenter = rb.worldCenterOfMass;
            place = rb.GetPointVelocity(rb.position);
            top = rb.GetRelativePointVelocity(Vector3.up);
            rb.MoveRotation(Quaternion.AngleAxis((ticks - 3) * 2, Vector3.forward));
            return;
        }
        center = rb.centerOfMass;
        worldCenter = rb.worldCenterOfMass;
        nearest = rb.ClosestPointOnBounds(rb.position + new Vector3(3, 0.2f, 0));
    }
}
