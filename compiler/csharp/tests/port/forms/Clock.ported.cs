using PurrNet.Cheetah;
using UnityEngine;

// Counts the ticks, and stops as it goes: both are written in the simulation's own form, as nothing in the game turns
// an object off
public class Clock : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
    }

    [On<Events.Destroyed>]
    void OnDestroyed()
    {
        ticks = -1;
    }
}
