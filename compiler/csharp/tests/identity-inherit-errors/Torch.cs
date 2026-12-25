using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// Under Lamp (Lamp.cs): its starts and stops by a name of Lamp's coroutine, and its stop of all, which reaches Lamp's.
public class Torch : Lamp
{
    public int sparks;

    IEnumerator Spark()
    {
        while (true)
        {
            sparks += 1;
            yield return null;
        }
    }

    protected override IEnumerator Fade()
    {
        yield return null;
        sparks -= 1;
    }

    [Simulate]
    protected override void Update()
    {
        base.Update();
        if (age == 1) StartCoroutine(nameof(Glow)); // expect: PCS0508
        if (age == 2) StartCoroutine(Spark()); // expect: PCS0915
        if (age == 3) StopCoroutine(nameof(Glow)); // expect: PCS0508
        if (age == 4) StopGlow();
        if (age == 6) StopAllCoroutines(); // expect: PCS0508
    }
}
