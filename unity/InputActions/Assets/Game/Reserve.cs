using PurrNet.Cheetah;
using UnityEngine;

// One of the Reserve scene's, two of them inactive. No simulated code of this
// project turns an object off, so an inactive one is in the match only where a field is set to it or the code looks for it.
public class Reserve : SimulatedIdentity
{
    public Reserve next;    // Inactive
    public Transform mark;  // Inactive, with nothing on it
    public int ticks, started, calls;
    public int nextTicks, nextStarted, markAt, on, all;

    [On<Events.Spawned>] void OnSpawned() => started += 1;

    [Simulate]
    void OnTick()
    {
        ticks += 1;
        if (next == null) return;
        next.Call();
        nextTicks = next.ticks;
        nextStarted = next.started;
        markAt = (int)mark.position.x;
        // Unity's spelling with a sort mode, as a game written before 6000.5 has it (which says it is obsolete)
#pragma warning disable CS0618
        on = FindObjectsByType<Reserve>(FindObjectsSortMode.None).Length;
        all = FindObjectsByType<Reserve>(FindObjectsInactive.Include, FindObjectsSortMode.None).Length;
#pragma warning restore CS0618
    }

    void Call() => calls += 1;
}
