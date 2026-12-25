using PurrNet.Cheetah;
using UnityEngine;

public class Sprout : SimulatedIdentity
{
    public int awakeAt, startedAt, grown;

    [On<Events.EarlySpawned>]
    void Prepare(Events.EarlySpawned spawned, ref Stamps stamps)
    {
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    // A handler that waits
    [On<Events.Spawned>]
    async PurrTask Begin(Events.Spawned e, Stamps stamps)
    {
        startedAt = stamps.next + 1;
        await Wait.Ticks(2);
        grown = 1;
    }
}
