using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A script turned off and on: what Unity sent it, when, and how often its Update and its coroutine ran.
public class Glow : SimulatedIdentity
{
    public int mark;
    public int awakes, enables, starts, disables;
    public int awakeAt, enabledAt, startedAt, disabledAt;
    public int updates, pulses;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e, ref Stamps stamps)
    {
        awakes += 1;
        awakeAt = stamps.next++;
        if (mark == 6) enabled = false; // The sixth turns itself off as it wakes
        if (mark == 7) enabled = true;  // ...and the seventh, saved off, on
    }

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e, ref Stamps stamps)
    {
        enables += 1;
        enabledAt = stamps.next++;
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e, ref Stamps stamps)
    {
        starts += 1;
        startedAt = stamps.next++;
        StartCoroutine(Pulse());
    }

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e, ref Stamps stamps)
    {
        disables += 1;
        disabledAt = stamps.next++;
        stamps.disables += 1;
    }

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e, ref Stamps stamps) => stamps.destroyed += mark;

    // The third turns itself off in its second Update
    [Simulate] public void OnTick()
    {
        updates += 1;
        if (mark == 3 && updates == 2) enabled = false;
    }

    IEnumerator Pulse()
    {
        while (true)
        {
            pulses += 1;
            yield return null;
        }
    }
}
