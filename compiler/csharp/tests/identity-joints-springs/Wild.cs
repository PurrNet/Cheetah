// A box with a hinge and a PurrSpringJoint whose springs are given what would take a joint away: NaN, infinities and a
// stiffness below none, and its own body for the PurrSpringJoint's connected body (which is the world, as Unity has it).
// Both stay, every number they give Box3D is one it takes, and the hinge holds the box where it is.

using PurrNet.Cheetah;
using UnityEngine;

public class Wild : SimulatedIdentity
{
    public float zero;
    public int ticks, there;
    PurrHingeJoint hinge;
    PurrSpringJoint spring;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        float nan = zero / zero, infinite = 1 / zero;
        if (ticks == 1)
        {
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.useSpring = true;
            hinge.spring = new JointSpring { spring = nan, damper = infinite, targetPosition = nan };
            spring = gameObject.AddComponent<PurrSpringJoint>();
            spring.connectedBody = GetComponent<PurrRigidbody>();
            spring.spring = -5;
            spring.damper = nan;
            spring.maxDistance = infinite;
            spring.tolerance = -1;
            return;
        }
        if (hinge == null || spring == null)
            return;
        there += 1;
        if (ticks == 5)
        {
            hinge.spring = new JointSpring { spring = infinite, damper = nan, targetPosition = -infinite };
            spring.spring = infinite;
            spring.minDistance = nan;
            spring.maxDistance = -infinite;
            spring.tolerance = nan;
        }
        if (ticks == 10)
        {
            hinge.spring = new JointSpring { spring = 3.0e38f, damper = 3.0e38f, targetPosition = 1e30f };
            spring.spring = 3.0e38f;
            spring.damper = 3.0e38f;
        }
    }
}
