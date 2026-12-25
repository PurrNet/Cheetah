// A bar hinged at its left edge, falling: its code limits the hinge to -10 to 30 degrees, and it rests at its upper
// limit, the bar turned -30
using PurrNet.Cheetah;
using UnityEngine;

public class Gate : SimulatedIdentity
{
    public int ticks;
    public float angle, upper, reference;
    public bool limited;

    [Simulate]
    void FixedUpdate()
    {
        var hinge = GetComponent<PurrHingeJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            var limits = hinge.limits;
            limits.min = -10;
            limits.max = 30;
            hinge.limits = limits;
            hinge.useLimits = true;
        }
        angle = hinge.jointAngle;
        upper = hinge.limits.max;
        limited = hinge.useLimits;
        reference = hinge.referenceAngle;
    }
}
