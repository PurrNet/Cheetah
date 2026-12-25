// The match's own time scale, where what the code writes can't be what it means: each once, with what to write.

using System.Collections;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Pauser : SimulatedIdentity
{
    public float speed;
    [Local] public float shown;

    // Faster than the match's own speed: refused
    [Command]
    public void Fast([Sender] PlayerID sender = default) => Match.timeScale = 2; // expect: PCS0516

    // What Unity refuses, written as a number
    [Command]
    public void Backwards([Sender] PlayerID sender = default) => Match.timeScale = -1; // expect: PCS0516

    [Command]
    public void Nothing([Sender] PlayerID sender = default) => Match.timeScale = float.NaN; // expect: PCS0516

    // One command for both: each choice is in range, so there is no hint that a higher value is held to 1 (PCS0942)
    [Command]
    public void SetPaused(bool pause, [Sender] PlayerID sender = default) => Match.timeScale = pause ? 0f : 1f;

    // A [View] is plain C#, where `Time.timeScale` is Unity's own scale, this machine's alone, as in `Update`
    [View]
    void Show() => Time.timeScale = 0.5f;

    // Set in a statement of its own, with `=` and the operators that work on what it is
    [Simulate]
    void Bump()
    {
        Match.timeScale++; // expect: PCS0516
        speed = (Match.timeScale = 0) + 1; // expect: PCS0516
    }

    // Nothing to refuse: the step's length where FixedUpdate calls it, and the tick's, scaled, where Tick does
    float Step() => Match.deltaTime;

    [Simulate]
    void FixedUpdate() => speed += Step();

    [Simulate]
    void Tick() => speed += Step();

    [View]
    void Shown() => shown = Time.timeScale;

    [Simulate]
    void Drive()
    {
        if (speed == 0) StartCoroutine(Drift()); // expect: PCS0915
    }

    // ...nor here: the frame's length as the coroutine starts, and the step's after each `WaitForFixedUpdate`
    IEnumerator Drift()
    {
        while (true)
        {
            speed += Match.deltaTime;
            yield return new WaitForFixedUpdate();
        }
    }
}
