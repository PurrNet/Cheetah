using PurrNet.Cheetah;
using UnityEngine;

// Another Physics.defaultMaxAngularSpeed for the bodies made from then on
public class TopDefault : SimulatedIdentity
{
    public float standard = 20;
    public int when = 10, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) Physics.defaultMaxAngularSpeed = standard;
    }
}
