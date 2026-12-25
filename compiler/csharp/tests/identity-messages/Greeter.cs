using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages and their forms, each the simulation's once it is marked. Written in an order Unity ignores
// (Spawned's first, OnEnable before Awake): the simulation runs them in Unity's.
public class Greeter : SimulatedIdentity
{
    public float speed = 2;
    public int awakeAt, enabledAt, startedAt, updates, steps;
    public int heard;       // What OnSpawned read of the Listener, which is spawned after this: its Awake had run
    public int sprouted;    // ...and of the Sprout this one's Awake spawned

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        startedAt = stamps.next;
        foreach (var listener in FindAll<Listener>())
            heard += listener.ready;
        foreach (var sprout in FindAll<Sprout>())
            sprouted += sprout.awakeAt;
    }

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e, ref Stamps stamps)
    {
        stamps.next += 1;
        enabledAt = stamps.next;
    }

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e, ref Stamps stamps)
    {
        stamps.next += 1;
        awakeAt = stamps.next;
        Spawn(new Sprout());
    }

    // Once a tick, not once a frame, and Match.deltaTime is the tick's length
    [Simulate]
    void Update()
    {
        updates += 1;
        transform.localPosition += Vector3.right * speed * Match.deltaTime;
    }

    [Simulate]
    void FixedUpdate() => steps += 1;
}
