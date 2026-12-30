using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Counts on after waits of each kind. Those in seconds are no whole number of ticks: one that is, Unity waits a frame longer for
public class Waits : SimulatedIdentity
{
    public int how, count, ticks, ended;
    public bool ready;
    Coroutine routine;

    [On<Events.Spawned>]
    void Begin()
    {
        if (how == 0) StartCoroutine(Frames());
        if (how == 1) StartCoroutine(Seconds(0.09f));
        if (how == 2) StartCoroutine(Steps());
        if (how == 3) StartCoroutine(Until());
        if (how == 4) StartCoroutine(While());
        if (how == 5) StartCoroutine(Outer());
        if (how == 6) routine = StartCoroutine(Seconds(0.09f));
        if (how == 7) StartCoroutine(nameof(Beat), 3);
        if (how == 8) { StartCoroutine(Seconds(0.09f)); StartCoroutine(Frames()); }
        if (how == 9) Invoke(nameof(Ring), 0.5f);
        if (how == 10) InvokeRepeating(nameof(Ring), 0.2f, 0.1f);
        if (how == 11) InvokeRepeating(nameof(Ring), 0.2f, 0.1f);
        if (how == 12) StartCoroutine(Seconds(0));
        if (how == 13) StartCoroutine(Breaks());
        if (how == 14) StartCoroutine(Seconds(0.07f));
        if (how == 15) StartCoroutine(Fade());
        if (how == 16) Invoke(nameof(Ring), 0);
        if (how == 17) StartCoroutine(Each());
    }

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == 25) ready = true;
        if (ticks == 32 && how == 6) StopCoroutine(routine);
        if (ticks == 32 && how == 7) StopCoroutine(nameof(Beat));
        if (ticks == 32 && how == 8) StopAllCoroutines();
        if (ticks == 32 && how == 11) CancelInvoke(nameof(Ring));
    }

    void Ring() { count++; }

    IEnumerator Frames() { for (int i = 0; i < 30; i++) { yield return null; count++; } ended = ticks; }

    IEnumerator Seconds(float seconds) { for (int i = 0; i < 8; i++) { yield return new WaitForSeconds(seconds); count++; } ended = ticks; }

    IEnumerator Steps() { for (int i = 0; i < 30; i++) { yield return new WaitForFixedUpdate(); count++; } ended = ticks; }

    IEnumerator Until() { yield return new WaitUntil(() => ready); count++; ended = ticks; }

    IEnumerator Each() { while (count < 500) { yield return new WaitUntil(() => ready); count++; } }

    IEnumerator While() { yield return new WaitWhile(() => !ready); count++; ended = ticks; }

    IEnumerator Outer() { count = 100; yield return Seconds(0.07f); count += 100; yield return StartCoroutine(Until()); count += 100; ended = ticks; }

    IEnumerator Beat(int by) { while (true) { yield return new WaitForSeconds(0.09f); count += by; } }

    IEnumerator Breaks() { for (int i = 0; i < 30; i++) { if (i == 7) yield break; count++; yield return null; } count = 1000; }

    IEnumerator Fade() { float t = 0; while (t < 1) { t += Match.deltaTime * 1.9f; count = (int)(t * 100); yield return null; } ended = ticks; }
}
