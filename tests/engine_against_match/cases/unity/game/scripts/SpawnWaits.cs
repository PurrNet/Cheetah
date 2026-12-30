using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// The same as StartWaits, as the compiler says to write it
public class SpawnWaits : SimulatedIdentity
{
    public int count, ticks;

    [Simulate]
    void FixedUpdate() { ticks++; }

    [On<Events.Spawned>]
    IEnumerator OnSpawned()
    {
        count = 1;
        yield return new WaitForSeconds(0.3f);
        count = 2;
        yield return null;
        count = 3;
    }
}
