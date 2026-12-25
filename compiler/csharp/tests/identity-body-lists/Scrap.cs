// A crate of metal that the Magnet pulls: its object is tagged Metal as it wakes, and it's destroyed on its thirtieth
// tick, after which the Magnet's list holds a reference to nothing, which it drops.

using PurrNet.Cheetah;
using UnityEngine;

public class Scrap : SimulatedIdentity
{
    public int ticks;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        gameObject.tag = "Metal";
    }

    [Simulate]
    void Rust()
    {
        ticks += 1;
        if (ticks == 30)
            Destroy(gameObject);
    }
}
