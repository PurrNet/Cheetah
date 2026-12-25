// A coroutine resumed by `WaitForFixedUpdate` is on the fixed step's side until it waits again, as Unity resumes it
// after the physics step: its `Match.deltaTime` is the step's whole length and `Match.time` the step's time, as in
// FixedUpdate, and so is a method it calls there. After `yield return null` they are the frame's again, scaled.

using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public class Stepper : SimulatedIdentity
{
    public int age, steps, frames;
    public float stepped, stepDelta, stepNow, paced, framed, frameDelta, frameNow;

    [Simulate]
    void Update()
    {
        age += 1;
        if (age == 1)
            StartCoroutine(Steps()); // expect: PCS0915
    }

    IEnumerator Steps()
    {
        while (true)
        {
            yield return new WaitForFixedUpdate();
            steps += 1;
            stepped += Match.deltaTime;
            stepDelta = Match.deltaTime;
            stepNow = Match.time;
            Pace();
            yield return null;
            frames += 1;
            framed += Match.deltaTime;
            frameDelta = Match.deltaTime;
            frameNow = Match.time;
        }
    }

    void Pace() => paced += Match.deltaTime;
}
