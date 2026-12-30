using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// As Halts, by a coroutine's name
public class Names : SimulatedIdentity
{
    public int way, age;
    public List<int> said = new List<int>();

    void Say(int word) => said.Add(age * 10 + word);

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age != 1) return;
        if (way == 1) StartCoroutine(nameof(Itself)); // expect: PCS0915
        if (way == 2) StartCoroutine(nameof(Outer)); // expect: PCS0915
        if (way == 3 || way == 4) StartCoroutine(nameof(Either)); // expect: PCS0915
        if (way == 4) StartCoroutine(Either()); // expect: PCS0915
    }

    IEnumerator Itself()
    {
        yield return null;
        StopCoroutine(nameof(Itself));
        Say(1);
        yield return null;
        Say(9);
    }

    IEnumerator Outer()
    {
        Say(1);
        yield return StopsOuter();
        Say(9);
    }

    IEnumerator StopsOuter()
    {
        yield return null;
        StopCoroutine(nameof(Outer));
        Say(2);
        yield return null;
        Say(3);
    }

    // Started by its name and by its call: a stop by the name ends the one, and the other goes on
    IEnumerator Either()
    {
        Say(1);
        yield return StopsEither();
        Say(4);
    }

    IEnumerator StopsEither()
    {
        yield return null;
        StopCoroutine(nameof(Either));
        Say(2);
        yield return null;
        Say(3);
    }
}
