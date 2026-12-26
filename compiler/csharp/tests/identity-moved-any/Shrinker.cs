using PurrNet.Cheetah;
using UnityEngine;

public class Shrinker : SimulatedIdentity
{
    public string what;

    [Simulate]
    void Shrink()
    {
        var found = GameObject.FindWithTag("Shrinks");
        if (found != null)
            Half(found.transform);
    }

    void Half(Transform one)
    {
        one.localScale = one.localScale * 0.5f; // expect: PCS0903
    }
}
