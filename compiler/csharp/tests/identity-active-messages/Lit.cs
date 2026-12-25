using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Every message Unity sends an object, each counted and stamped with the order it ran in; a coroutine that burns a
// tick at a time and a later call that ticks, both started in Start.
public class Lit : SimulatedIdentity
{
    public int mark;
    public int awakes, enables, starts, disables;
    public int awakeAt, enabledAt, startedAt, disabledAt;
    public int updates, burns, ticks;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e, ref Stamps stamps)
    {
        awakes += 1;
        stamps.next += 1;
        awakeAt = stamps.next;
    }

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e, ref Stamps stamps)
    {
        enables += 1;
        stamps.next += 1;
        enabledAt = stamps.next;
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e, ref Stamps stamps)
    {
        starts += 1;
        stamps.next += 1;
        startedAt = stamps.next;
        StartCoroutine(Burn());
        InvokeRepeating(nameof(Tick), 0.1f, 0.1f);
    }

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e, ref Stamps stamps)
    {
        disables += 1;
        stamps.disables += 1;
        stamps.next += 1;
        disabledAt = stamps.next;
    }

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e, ref Stamps stamps) => stamps.destroyed += mark;

    [Simulate] public void OnTick() => updates += 1;

    // Stopped as the object is turned off, and not started again as it is turned on, as Unity's
    IEnumerator Burn()
    {
        while (true)
        {
            burns += 1;
            yield return null;
        }
    }

    // ...where a later call goes on: Unity's Invoke runs on an object that is off
    void Tick() => ticks += 1;
}
