using PurrNet.Cheetah;
using UnityEngine;

// What is left of a float by %
public class Remainder : SimulatedIdentity
{
    public int ticks;
    public float left;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        left = (ticks * 0.3f - 2) % 1.5f;
    }
}
