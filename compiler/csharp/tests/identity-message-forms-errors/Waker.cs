using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A message that takes its event already keeps its parameter, and a coroutine stays one
public class Waker : SimulatedIdentity
{
    public int woken;
    public bool ready;

    [On<Events.EarlySpawned>]
    void Awake(Events.EarlySpawned spawned) // expect: PCS0584
    {
        woken = 1;
    }

    [On<Events.Disabled>]
    IEnumerator OnDisable() // expect: PCS0584
    {
        yield return new WaitForSeconds(1);
        ready = false;
    }
}
