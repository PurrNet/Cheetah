using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// When a test is asked, and the tick the coroutine goes on in: one that is so as it's yielded goes on a tick later and
// isn't asked again, and else it's asked each tick until it is
public class Asker : SimulatedIdentity
{
    public int age, readyAt, asked, wentOn;
    public bool ready;

    [Simulate] public void OnTick()
    {
        age += 1;
        ready = age == readyAt;
        if (age == 2) StartCoroutine(Waits()); // expect: PCS0915
    }

    bool Ask()
    {
        asked += 1;
        return ready;
    }

    IEnumerator Waits()
    {
        yield return new WaitUntil(() => Ask());
        wentOn = age;
    }
}
