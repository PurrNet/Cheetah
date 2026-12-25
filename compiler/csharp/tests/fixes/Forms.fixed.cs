using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages marked, written in the simulation's own forms: a mark on the line of its head, one on its own line
// under a comment, a message that takes its event already, a coroutine
public class Forms : SimulatedIdentity
{
    public int woken;
    public float age;
    public bool ready;

    [On<Events.EarlySpawned>] void OnEarlySpawned(Events.EarlySpawned spawned) { woken = 1; }

    /// <summary>Older every tick.</summary>
    [Simulate]
    private void OnTick()
    {
        age += Match.deltaTime;
    }

    [On<Events.Disabled>]
    IEnumerator OnDisabled()
    {
        yield return new WaitForSeconds(1);
        ready = false;
    }
}
