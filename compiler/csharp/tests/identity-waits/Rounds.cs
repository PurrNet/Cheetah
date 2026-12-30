using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A loop around each wait goes round once a tick, whatever it waits for, as Unity's goes round once a frame
// (UnityWaitsTests): a test that is so already, another coroutine that ends at once, one that has ended
public class Rounds : SimulatedIdentity
{
    public int nulls, untils, whiles, seconds, reals, nothings, insides, ticks, started, startedTicks, overs, named, passed;
    Coroutine over;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        over = StartCoroutine(Nothing());
        StartCoroutine(Nulls());
        StartCoroutine(Untils());
        StartCoroutine(Whiles());
        StartCoroutine(NoSeconds());
        StartCoroutine(NoRealSeconds());
        StartCoroutine(Nothings());
        StartCoroutine(Insides());
        StartCoroutine(Ticks());
        StartCoroutine(Started());
        StartCoroutine(StartedTicks());
        StartCoroutine(Overs());
        StartCoroutine(Named());
        StartCoroutine(Passed(1));
    }

    IEnumerator Nothing() { yield break; }
    IEnumerator NothingInside() { yield return Nothing(); }
    IEnumerator OneTick() { yield return null; }

    IEnumerator Nulls() { while (true) { yield return null; nulls += 1; } }
    IEnumerator Untils() { while (true) { yield return new WaitUntil(() => nulls >= 0); untils += 1; } }
    IEnumerator Whiles() { while (true) { yield return new WaitWhile(() => nulls < 0); whiles += 1; } }
    IEnumerator NoSeconds() { while (true) { yield return new WaitForSeconds(0); seconds += 1; } }
    IEnumerator NoRealSeconds() { while (true) { yield return new WaitForSecondsRealtime(0); reals += 1; } }
    IEnumerator Nothings() { while (true) { yield return Nothing(); nothings += 1; } }
    IEnumerator Insides() { while (true) { yield return NothingInside(); insides += 1; } }
    IEnumerator Ticks() { while (true) { yield return OneTick(); ticks += 1; } }
    IEnumerator Started() { while (true) { yield return StartCoroutine(Nothing()); started += 1; } }
    IEnumerator StartedTicks() { while (true) { yield return StartCoroutine(OneTick()); startedTicks += 1; } }
    IEnumerator Overs() { while (true) { yield return over; overs += 1; } }
    IEnumerator Named() { while (true) { yield return StartCoroutine(nameof(Nothing)); named += 1; } }

    // Under an `if`, whose `else` is the C#'s own
    IEnumerator Passed(int by)
    {
        while (true)
        {
            if (by > 0) yield return new WaitUntil(() => by > 0);
            else yield return new WaitWhile(() => by > 0);
            passed += by;
        }
    }
}
