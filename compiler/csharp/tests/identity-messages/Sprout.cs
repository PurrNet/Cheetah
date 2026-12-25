using PurrNet.Cheetah;
using UnityEngine;

public class Sprout : SimulatedIdentity
{
    public int awakeAt, startedAt, grown;

    // With the event it hears, which holds nothing
    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned spawned, ref Stamps stamps)
    {
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    // A Spawned handler that waits, as a coroutine `IEnumerator Start()` does in Unity
    [On<Events.Spawned>]
    async PurrTask OnSpawned(Events.Spawned e, Stamps stamps)
    {
        startedAt = stamps.next + 1;
        await Wait.Ticks(2);
        grown = 1;
    }
}
