using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// A wait kept so Unity makes no garbage: a field's, a static's, a local's. Each count is beside its twin's, which makes
// its wait where it yields it
public class Beats : SimulatedIdentity
{
    const float Step = 0.1f;
    readonly WaitForSeconds beat = new WaitForSeconds(Step);
    static readonly WaitForSeconds Long = new WaitForSeconds(0.2f);
    WaitForFixedUpdate step = new WaitForFixedUpdate();
    public int ticks, beats, longs, steps, locals, changed;
    public int beats2, longs2, steps2, locals2, changed2;

    [On<Events.Spawned>]
    void Begin()
    {
        StartCoroutine(Beating());
        StartCoroutine(Longs());
        StartCoroutine(Steps());
        StartCoroutine(Locals(0.15f));
        StartCoroutine(Beating2());
        StartCoroutine(Longs2());
        StartCoroutine(Steps2());
        StartCoroutine(Locals2(0.15f));
    }

    [Simulate] void Tick() { ticks++; }

    IEnumerator Beating() { while (true) { yield return beat; beats++; } }

    IEnumerator Longs() { while (true) { longs++; yield return Long; } }

    IEnumerator Steps() { for (int i = 0; i < 25; i++) { yield return this.step; steps++; } }

    IEnumerator Locals(float seconds)
    {
        var wait = new WaitForSeconds(seconds);
        WaitForSeconds one = new WaitForSeconds(1);
        for (int i = 0; i < 4; i++) { yield return wait; locals++; }
        yield return one;
        wait = new WaitForSeconds(seconds * 2);
        while (true) { changed++; yield return wait; }
    }

    IEnumerator Beating2() { while (true) { yield return new WaitForSeconds(Step); beats2++; } }

    IEnumerator Longs2() { while (true) { longs2++; yield return new WaitForSeconds(0.2f); } }

    IEnumerator Steps2() { for (int i = 0; i < 25; i++) { yield return new WaitForFixedUpdate(); steps2++; } }

    IEnumerator Locals2(float seconds)
    {
        for (int i = 0; i < 4; i++) { yield return new WaitForSeconds(seconds); locals2++; }
        yield return new WaitForSeconds(1);
        while (true) { changed2++; yield return new WaitForSeconds(seconds * 2); }
    }
}
