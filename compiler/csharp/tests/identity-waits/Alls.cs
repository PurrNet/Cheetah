using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// As Halts, by StopAllCoroutines, which ends the inner at its next yield too
public class Alls : SimulatedIdentity
{
    public int way, age;
    public List<int> said = new List<int>();

    void Say(int word) => said.Add(age * 10 + word);

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age != 1) return;
        if (way == 1) StartCoroutine(Outer()); // expect: PCS0915
        if (way == 2) StartCoroutine(Itself()); // expect: PCS0915
    }

    IEnumerator Outer()
    {
        Say(1);
        yield return StopsAll();
        Say(9);
    }

    IEnumerator StopsAll()
    {
        yield return null;
        StopAllCoroutines();
        Say(2);
        yield return null;
        Say(3);
    }

    // ...and what it would wait for next never begins
    IEnumerator Itself()
    {
        yield return null;
        StopAllCoroutines();
        Say(2);
        yield return Two();
        Say(9);
    }

    IEnumerator Two()
    {
        Say(7);
        yield return null;
        Say(8);
    }
}
