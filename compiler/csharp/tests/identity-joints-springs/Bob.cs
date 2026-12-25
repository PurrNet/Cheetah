// A ball of a kilogram hung from the world by the PurrSpringJoint its first tick adds, its spring 50 newtons a meter with a
// damper of 10: it falls its weight's stretch and the Tolerance below where it was, 0.196 and 0.025 meters, and rests
// there. At tick 50 its Max Distance is set to 1: it rests a meter further down. Each tick reads its spring's numbers
// back, and finds it by GetComponent<PurrSpringJoint>().

using PurrNet.Cheetah;
using UnityEngine;

public class Bob : SimulatedIdentity
{
    public float stiffness, damper, minDistance, maxDistance, tolerance;
    public int ticks, found;
    PurrSpringJoint spring;

    [Simulate]
    void FixedUpdate()
    {
        ticks += 1;
        if (ticks == 1)
        {
            spring = gameObject.AddComponent<PurrSpringJoint>();
            spring.spring = 50;
            spring.damper = 10;
            return;
        }
        if (spring == null)
            return;
        if (GetComponent<PurrSpringJoint>())
            found += 1;
        stiffness = spring.spring;
        damper = spring.damper;
        minDistance = spring.minDistance;
        maxDistance = spring.maxDistance;
        tolerance = spring.tolerance;
        if (ticks == 50)
            spring.maxDistance = 1;
    }
}
