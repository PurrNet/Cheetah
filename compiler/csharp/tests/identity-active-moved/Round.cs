using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// What Unity sends each, counted
public class Round : SimulatedIdentity
{
    public int n;
    public int awakes, enables, disables, starts, updates, flown;

    [On<Events.EarlySpawned>] void OnEarlySpawned() => awakes++;
    [On<Events.Enabled>] void OnEnabled() => enables++;
    [On<Events.Disabled>] void OnDisabled() => disables++;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        starts++;
        StartCoroutine(Fly());
    }

    [Simulate] public void OnTick() => updates++;

    IEnumerator Fly()
    {
        while (true)
        {
            flown++;
            yield return null;
        }
    }
}
