// A hinge given what would take a joint away: NaN and infinities for its anchors, its axis, its limits, its motor and its
// Break Force, and its own body for its connected body (which is the world, as Unity has it). It stays, and holds the
// box where it is.

using PurrNet.Cheetah;
using UnityEngine;

public class Safe : SimulatedIdentity
{
    public float zero, angle;
    public int ticks, there;
    PurrHingeJoint hinge;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        float nan = zero / zero, infinite = 1 / zero;
        if (ticks == 1)
        {
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.connectedBody = GetComponent<PurrRigidbody>();
            hinge.anchor = new Vector3(infinite, nan, 0);
            hinge.axis = new Vector3(nan, nan, nan);
            hinge.useLimits = true;
            hinge.limits = new JointLimits { min = nan, max = -infinite };
            hinge.useMotor = true;
            hinge.motor = new JointMotor { targetVelocity = infinite, force = nan };
            return;
        }
        if (hinge == null)
            return;
        there += 1;
        angle = hinge.angle;
        if (ticks == 5)
        {
            hinge.axis = new Vector3(0, 0, nan);
            hinge.connectedAnchor = new Vector3(nan, infinite, -infinite);
            hinge.anchor = new Vector3(nan, 0, 0);
            hinge.breakForce = nan;
            hinge.connectedBody = hinge.GetComponent<PurrRigidbody>();
        }
    }
}
