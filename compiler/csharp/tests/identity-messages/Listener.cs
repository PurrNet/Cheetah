using PurrNet.Cheetah;
using UnityEngine;

public class Listener : SimulatedIdentity
{
    public Greeter greeter;
    public int ready;
    public int awakeAt, startedAt, age;
    public int heard;       // What OnSpawned read of the Greeter, which is spawned before this

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e, ref Stamps stamps)
    {
        ready = 1;
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        startedAt = stamps.next;
        if (greeter != null) heard = greeter.awakeAt;
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 3) Destroy(gameObject);
    }

    // As the entity goes, its components still there to read: OnDisable first, as Unity sends them
    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.destroyedAt = stamps.next;
        stamps.lastAge = age;
    }

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.disabledAt = stamps.next;
    }
}
