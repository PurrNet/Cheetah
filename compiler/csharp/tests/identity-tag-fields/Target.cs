using PurrNet.Cheetah;
using UnityEngine;

// What the guard watches: an "Enemy" as it is made, and a "Dead" one from its third tick on
public class Target : SimulatedIdentity
{
    public int ticks;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Enemy";
    }

    [Simulate] public void OnTick()
    {
        ticks++;
        if (ticks == 3) tag = "Dead";
    }
}
