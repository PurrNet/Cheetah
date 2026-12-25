using PurrNet.Cheetah;
using UnityEngine;

// Ordering against a simulated class that has no `[Simulate]` methods
public class Fader : SimulatedIdentity
{
    public float level;

    [Simulate, After<Idle>]
    void Fade() // expect: PCS0519
    {
        level -= Match.deltaTime;
    }
}
