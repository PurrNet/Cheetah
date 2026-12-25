// A box on a spring of 2 hertz, made 4 hertz with a damping ratio of 0.25
using PurrNet.Cheetah;
using UnityEngine;

public class Bouncer : SimulatedIdentity
{
    public int ticks;
    public float frequency, damping, distance;

    [Simulate]
    void FixedUpdate()
    {
        var spring = GetComponent<PurrSpringJoint2D>();
        ticks += 1;
        if (ticks == 1)
        {
            spring.frequency = 4;
            spring.dampingRatio = 0.25f;
        }
        frequency = spring.frequency;
        damping = spring.dampingRatio;
        distance = spring.distance;
    }
}
