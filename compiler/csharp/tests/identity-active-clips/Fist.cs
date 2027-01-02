using PurrNet.Cheetah;
using UnityEngine;

// A hitbox that a clip of its fighter's turns on and off. The game's code turns nothing, so what hears the turns is there
// only where the bake says that a clip does (bake.purr)
public class Fist : SimulatedIdentity
{
    public int hits, swings, rests, ticks;

    [On<Events.EarlySpawned>] void OnEarlySpawned() => hits = 1;

    [On<Events.Enabled>]
    void OnEnabled()
    {
        hits = 0;
        swings++;
    }

    [On<Events.Disabled>] void OnDisabled() => rests++;

    [Simulate] public void OnTick() => ticks++;
}
