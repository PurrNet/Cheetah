using System.Collections;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// A loop over what `FindAll<T>()` finds that waits, and a method other code calls that loops: what is refused of
// them. The forms that compile are in ../identity-found-waits.
public class FoundWaits : SimulatedIdentity
{
    public int told;
    public List<int> kept = new List<int>();

    [Simulate]
    void Update()
    {
        if (told == 0)
        {
            StartCoroutine(AtOnce()); // expect: PCS0915
        }
        // A method that loops, called where rows go at once: every row would go over them beside the others
        foreach (var animal in FindAll<Animal>().Parallel())
        {
            if (animal.legs > Legged()) continue; // expect: PCS0525
        }
        Starter();
    }

    int Legged()
    {
        int n = 0;
        foreach (var animal in FindAll<Animal>()) n += animal.legs;
        return n;
    }

    // Rows that go at once can't wait: each would wait by itself
    IEnumerator AtOnce()
    {
        foreach (var animal in FindAll<Animal>().Parallel()) // expect: PCS0508
        {
            told += animal.legs;
            yield return null;
        }
    }

    // A method that starts one is a plain function, which sorts
    void Starter()
    {
        kept.Sort();
        StartCoroutine(AtOnce()); // expect: PCS0915
    }
}
