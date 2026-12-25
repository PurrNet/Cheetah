// A ball on a rope of 2 meters to the world, made 1 at its tenth tick
using PurrNet.Cheetah;
using UnityEngine;

public class Pendulum : SimulatedIdentity
{
    public int ticks;
    public float distance;
    public bool rope;

    [Simulate]
    void FixedUpdate()
    {
        var joint = GetComponent<PurrDistanceJoint2D>();
        ticks += 1;
        if (ticks == 10)
            joint.distance = 1;
        distance = joint.distance;
        rope = joint.maxDistanceOnly;
    }
}
