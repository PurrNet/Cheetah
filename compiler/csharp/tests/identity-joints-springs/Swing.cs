// A box of a kilogram hinged to the world at its middle about the up axis at its first tick, its spring 20 newton meters
// a radian with a damper of 3, toward 45 degrees: it turns there and rests, its inertia about the axis a sixth of a
// kilogram square meter. At tick 60 the spring's target is set to -30, the spring read, changed and set as a value, and
// the spring made one of acceleration (useAcceleration) of 120 with a damper of 18, which on that inertia springs as
// the 20 and 3 did; at tick 90 its spring is turned off. Each tick reads the hinge's
// angle, whether its spring is on and of acceleration, and its spring.

using PurrNet.Cheetah;
using UnityEngine;

public class Swing : SimulatedIdentity
{
    public float angle, stiffness, damper, target;
    public bool on, accelerated;
    public int ticks;
    PurrHingeJoint hinge;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            hinge = gameObject.AddComponent<PurrHingeJoint>();
            hinge.axis = Vector3.up;
            hinge.useSpring = true;
            hinge.spring = new JointSpring { spring = 20, damper = 3, targetPosition = 45 };
            return;
        }
        if (hinge == null)
            return;
        angle = hinge.angle;
        on = hinge.useSpring;
        accelerated = hinge.useAcceleration;
        stiffness = hinge.spring.spring;
        damper = hinge.spring.damper;
        target = hinge.spring.targetPosition;
        if (ticks == 60)
        {
            var spring = hinge.spring;
            spring.targetPosition = -30;
            spring.spring = 120;
            spring.damper = 18;
            hinge.spring = spring;
            hinge.useAcceleration = true;
        }
        if (ticks == 90)
            hinge.useSpring = false;
    }
}
