// What a loop over FindAll<T>() of a component struct refuses: its rows are one tick's values, read.
// The forms that compile are in ../identity-finds-structs.
using System.Collections;
using PurrNet.Cheetah;
using UnityEngine;

public struct Ember : IComponent
{
    public Vector3 at;
    public float heat;
}

public class Hearth : SimulatedIdentity
{
    public float warmth;

    [Simulate]
    void Update()
    {
        if (warmth == 0) StartCoroutine(Glow()); // expect: PCS0915
        foreach (var ember in FindAll<Ember>())
            ember.at.Normalize(); // expect: PCS0525
    }

    IEnumerator Glow()
    {
        foreach (var ember in FindAll<Ember>()) // expect: PCS0525
        {
            warmth += ember.heat;
            yield return null;
        }
    }
}
