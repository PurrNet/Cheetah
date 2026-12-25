using PurrNet.Cheetah;
using UnityEngine;

// Counts the ticks, and stops as it goes. The game turns objects off (Coin), and a Timer may share one: its `OnDestroy`
// runs only for an object that has been on, and so does its form
public class Timer : SimulatedIdentity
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
