using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine that goes through `Instance` and through a static that changes. What it reaches before its first wait
// runs inside the method that starts it, and is that method's reach; what it reaches after is its task's own, at the
// end of a tick. `Instance` is asked for again each time the coroutine goes on: the Manager there then.
public class Herald : SimulatedIdentity
{
    public static int Heard;

    public int age, before, after, seenScore, heardThen;

    [Simulate] public void OnTick()
    {
        age++;
        if (age == 2) StartCoroutine(Announce()); // expect: PCS0915
    }

    IEnumerator Announce()
    {
        Manager.Instance.heralded += 1; // expect: PCS0938
        Heard += 1;
        before = age;
        yield return null;
        Manager.Instance.heralded += 10;
        Heard += 10;
        yield return null;
        seenScore = Manager.Instance.score;
        heardThen = Heard;
        after = age;
    }
}
