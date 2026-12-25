using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Later calls and coroutines asked of by their names: the class
// asks `IsInvoking`, so each method it invokes later has a count of its cancels and a count of the calls waiting,
// and it starts its coroutines by their names and stops them by those, so each has a count of its stops. Each alarm is
// told the tick to do each thing in (0: never).
public class Alarm : SimulatedIdentity
{
    public int age;
    public int cancelRing, cancelAll, stopFlash, stopBlink, stopAll, again;
    public int rings, ringAt, chimes, flashes, blinks, done;
    public int ringing, any, askedAgain;
    public bool ready;

    void Ring()
    {
        rings += 1;
        ringAt = age;
    }

    void Chime() => chimes += 1;

    // Counts every tick until it is stopped
    IEnumerator Flash()
    {
        while (true)
        {
            flashes += 1;
            yield return null;
        }
    }

    // Each kind of wait, each followed by the test that ends it
    IEnumerator Blink(int times)
    {
        for (int i = 0; i < times; i++)
        {
            blinks += 1;
            yield return new WaitForSeconds(0.2f);
        }
        yield return new WaitUntil(() => ready);
        if (ready) yield return null;
        done = age;
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            Invoke(nameof(Ring), 0.5f);
            InvokeRepeating(nameof(Chime), 0.1f, 0.2f);
            StartCoroutine(nameof(Flash)); // expect: PCS0915
            StartCoroutine(nameof(Blink), 2); // expect: PCS0915
        }
        if (age == cancelRing) CancelInvoke(nameof(Ring));
        if (age == cancelAll) CancelInvoke();
        if (age == stopFlash) StopCoroutine(nameof(Flash));
        if (age == stopBlink) StopCoroutine("Blink");
        if (age == stopAll) StopAllCoroutines();
        if (age == again && !IsInvoking(nameof(Ring)))
        {
            Invoke(nameof(Ring), 0.2f);
            askedAgain += 1;
        }
        ringing = IsInvoking(nameof(Ring)) ? 1 : 0;
        any = IsInvoking() ? 1 : 0;
        if (age == 9) ready = true;
    }
}
