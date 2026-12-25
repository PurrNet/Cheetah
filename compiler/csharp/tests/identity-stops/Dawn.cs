using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

// What Unity's own run has (UnityStopsTests): `IEnumerator Start()`, which Unity starts by its name, is ended by
// `StopCoroutine("Start")`; a start by a name hands `2` and `0.5`, a `double`, to a coroutine that takes a `float` as
// `2f` and `0.5f`, and `-2.7f` to one that takes an `int` as -2, toward zero; and one starts a coroutine that takes
// nothing by its name alone (a value handed to it would go nowhere, and is refused: identity-errors, Waits.cs).
public class Dawn : SimulatedIdentity
{
    public int age, rises, chimes, steps;
    public float glow, dim;

    [On<Events.Spawned>]
    IEnumerator Start()
    {
        while (true)
        {
            rises += 1;
            yield return null;
        }
    }

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 1)
        {
            StartCoroutine(nameof(Brighten), 2); // expect: PCS0915
            StartCoroutine(nameof(Chime)); // expect: PCS0915
            StartCoroutine(nameof(Dim), 0.5); // expect: PCS0915
            StartCoroutine(nameof(Step), -2.7f); // expect: PCS0915
        }
        if (age == 3) StopCoroutine("Start");
    }

    IEnumerator Brighten(float by)
    {
        while (true)
        {
            glow += by;
            yield return null;
        }
    }

    IEnumerator Dim(float by)
    {
        while (true)
        {
            dim += by;
            yield return null;
        }
    }

    IEnumerator Step(int by)
    {
        while (true)
        {
            steps += by;
            yield return null;
        }
    }

    IEnumerator Chime()
    {
        while (true)
        {
            chimes += 1;
            yield return null;
        }
    }
}
