using PurrNet.Cheetah;
using UnityEngine;

// Another gravity for the whole match, from a tick on
public class GravitySetter : SimulatedIdentity
{
    public Vector3 gravity = new Vector3(0, -2, 0);
    public int when = 20, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) Physics.gravity = gravity;
    }
}
