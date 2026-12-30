using PurrNet.Cheetah;
using UnityEngine;

// Gives its object another layer at a tick
public class Relayer : SimulatedIdentity
{
    public int when = 30, to = 8, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) gameObject.layer = to;
    }
}
