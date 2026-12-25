using PurrNet.Cheetah;
using UnityEngine;

public class Listener : SimulatedIdentity
{
    public Greeter greeter;
    public int ready;
    public int awakeAt, startedAt, age;
    public int heard;       // What Begin read of the Greeter, which is spawned before this

    [On<Events.EarlySpawned>]
    void Prepare(Events.EarlySpawned e, ref Stamps stamps)
    {
        ready = 1;
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    [On<Events.Spawned>]
    void Begin(Events.Spawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        startedAt = stamps.next;
        if (greeter != null) heard = greeter.awakeAt;
    }

    [Simulate]
    void Tick()
    {
        age += 1;
        if (age == 3) Destroy(gameObject);
    }

    // As the entity goes, its components still there to read: in the order they are written
    [On<Events.Destroyed>]
    void Unlit(Events.Destroyed e, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.disabledAt = stamps.next;
    }

    [On<Events.Destroyed>]
    void Gone(Events.Destroyed e, ref Stamps stamps)
    {
        stamps.next += 1;
        stamps.destroyedAt = stamps.next;
        stamps.lastAge = age;
    }
}
