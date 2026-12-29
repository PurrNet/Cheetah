using PurrNet.Cheetah;
using UnityEngine;

// Tells a log of each thing Unity calls of it
public class Life : SimulatedIdentity
{
    public Log log;
    public string mark = "a";
    public string own = "";
    public int starts, awakes;
    public float fixedUpdates; // (no int: two of them may be a tick apart and still the same)

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() { awakes++; Tell("A"); }

    [On<Events.Enabled>]
    void OnEnabled() { Tell("E"); }

    [On<Events.Spawned>]
    void OnSpawned() { starts++; Tell("S"); }

    [Simulate]
    void FixedUpdate() { if (fixedUpdates == 0) Tell("F"); fixedUpdates++; }

    [On<Events.Disabled>]
    void OnDisabled() { Tell("D"); }

    [On<Events.Destroyed>]
    void OnDestroyed() { Tell("X"); }

    void Tell(string what)
    {
        own += what;
        if (log != null) log.said += mark + what + " ";
    }
}
