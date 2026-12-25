// A trigger with a ball in it: OnTriggerStay is the physics step's, so it runs a step, and not at all while the match
// is paused. Its coroutines begin as it is spawned: a wait of 0.1 seconds is over in the tick five single ones are.

using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Zone : SimulatedIdentity
{
    public int stays, steps;
    public float held;
    public int waited, counted;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        StartCoroutine(Waits());
        StartCoroutine(Counts());
    }

    IEnumerator Waits()
    {
        yield return new WaitForSeconds(0.1f);
        waited = steps;
    }

    IEnumerator Counts()
    {
        for (int i = 0; i < 5; i++)
            yield return null;
        counted = steps;
    }

    [Simulate]
    public void FixedUpdate() => steps += 1;

    [On<Events.Touched>]
    void OnTriggerStay(Collider other)
    {
        stays += 1;
        held += Match.deltaTime;
    }

    [Command]
    public void Pause([Sender] PlayerID sender = default) => Match.timeScale = 0;

    [Command]
    public void Halve([Sender] PlayerID sender = default) => Match.timeScale = 0.5f;

    [Command]
    public void Resume([Sender] PlayerID sender = default) => Match.timeScale = 1;
}
