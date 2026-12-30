using System.Collections;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A coroutine that stops itself goes on to its next yield and ends there; and one run in another's frame that stops
// that one goes on to its own end. Each says the tick * 10 + a word: what Unity's own say in the frames after the start
// (UnityWaitsTests), with the start in tick 1.
public class Halts : SimulatedIdentity
{
    public int way, age;
    public List<int> said = new List<int>();
    Coroutine outer, held;

    void Say(int word) => said.Add(age * 10 + word);

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age != 1) return;
        if (way == 1) outer = StartCoroutine(Itself()); // expect: PCS0915
        if (way == 2) outer = StartCoroutine(ItselfThenAnother()); // expect: PCS0915
        if (way == 3) outer = StartCoroutine(Outer()); // expect: PCS0915
        if (way == 4) outer = StartCoroutine(Outermost()); // expect: PCS0915
        if (way == 5) outer = StartCoroutine(OuterStarted()); // expect: PCS0915
        if (way == 6) StartCoroutine(Holder()); // expect: PCS0915
    }

    IEnumerator Itself()
    {
        yield return null;
        Say(1);
        StopCoroutine(outer);
        Say(2);
        yield return null;
        Say(9);
    }

    IEnumerator ItselfThenAnother()
    {
        yield return null;
        StopCoroutine(outer);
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

    IEnumerator Outer()
    {
        Say(1);
        yield return StopsOuter();
        Say(9);
    }

    IEnumerator Outermost()
    {
        Say(1);
        yield return Middle();
        Say(9);
    }

    IEnumerator Middle()
    {
        yield return StopsOuter();
        Say(5);
        yield return null;
        Say(6);
    }

    IEnumerator OuterStarted()
    {
        Say(1);
        yield return StartCoroutine(StopsOuter());
        Say(9);
    }

    IEnumerator StopsOuter()
    {
        yield return null;
        StopCoroutine(outer);
        Say(2);
        yield return null;
        Say(3);
        yield return null;
        Say(4);
    }

    IEnumerator Holder()
    {
        held = StartCoroutine(StopsHeld());
        yield return held;
        Say(9);
    }

    IEnumerator StopsHeld()
    {
        yield return null;
        StopCoroutine(held);
        Say(2);
        yield return null;
        Say(3);
    }
}
