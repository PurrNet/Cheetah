using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Unity's own way to begin a level: Start as a coroutine
public class StartWaits : SimulatedIdentity
{
    public int count, ticks;

    [Simulate]
    void FixedUpdate() { ticks++; }

    IEnumerator Start()
    {
        count = 1;
        yield return new WaitForSeconds(0.3f);
        count = 2;
        yield return null;
        count = 3;
    }
}
