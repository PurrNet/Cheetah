using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages on a class others derive from: an entity gets the body its class has, whichever class declares
// it, in Unity's order (Awake, then OnEnable, then every Start). This file comes before the classes under it, so
// what is written first is Mover's: the order is the messages', not the files'.
public class Mover : SimulatedIdentity
{
    public int awakeAt, enabledAt, startedAt, paced, steps, laps;

    protected virtual int Pace() => 1;

    // Runner overrides it, and so Sprinter, under Runner, has Runner's
    [On<Events.EarlySpawned>]
    protected virtual void Awake(ref Stamps stamps)
    {
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    // No class overrides it: every entity of each class runs this one, after its own class's Awake
    [On<Events.Enabled>]
    void OnEnable(ref Stamps stamps)
    {
        stamps.next += 1;
        enabledAt = stamps.next;
    }

    // Sprinter overrides it, and Jogger runs it with a Pace of its own
    [On<Events.Spawned>]
    protected virtual void Start(ref Stamps stamps)
    {
        stamps.next += 1;
        startedAt = stamps.next;
        paced = Pace();
    }

    [Simulate]
    protected virtual void Update()
    {
        steps += Pace();
        laps = Track.Instance.lap; // expect: PCS0938
    }
}
