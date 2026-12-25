using PurrNet.Cheetah;
using UnityEngine;

// identity-messages' Greeter with each moment heard under a name of its own (spelling.txt: the same game): the event
// it hears is its parameter's, and the order of two that hear one event is the order they are written in.
public class Greeter : SimulatedIdentity
{
    public float speed = 2;
    public int awakeAt, enabledAt, startedAt, updates, steps;
    public int heard;       // What Begin read of the Listener, which is spawned after this: its Prepare had run
    public int sprouted;    // ...and of the Sprout this one's Prepare spawned

    [On<Events.Spawned>]
    void Begin(Events.Spawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        startedAt = stamps.next;
        foreach (var listener in FindAll<Listener>())
            heard += listener.ready;
        foreach (var sprout in FindAll<Sprout>())
            sprouted += sprout.awakeAt;
    }

    [On<Events.EarlySpawned>]
    void Prepare(Events.EarlySpawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        awakeAt = stamps.next;
        Spawn(new Sprout());
    }

    [On<Events.EarlySpawned>]
    void Lit(Events.EarlySpawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        enabledAt = stamps.next;
    }

    // Once a tick, and Match.deltaTime is the tick's length
    [Simulate]
    void Move()
    {
        updates += 1;
        transform.localPosition += Vector3.right * speed * Match.deltaTime;
    }

    [Simulate]
    void Step() => steps += 1;
}
