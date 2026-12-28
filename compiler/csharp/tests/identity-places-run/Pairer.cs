using PurrNet.Cheetah;
using UnityEngine;

// Two names of one object: what the second line reads of the one is what the first left in the other
public class Pairer : SimulatedIdentity
{
    public Paired one, other;
    public bool done;
    public Vector3 left, size;

    [Simulate]
    void Pair()
    {
        if (done || one == null || other == null) return;
        done = true;
        one.transform.localPosition = new Vector3(1, 2, 3); // expect: PCS0903
        one.transform.localPosition = other.transform.localPosition * 2f;
        one.transform.localScale = new Vector3(4, 1, 1);
        one.transform.localScale = Vector3.Max(other.transform.localScale, new Vector3(2, 2, 2));
    }

    [Simulate]
    void Look()
    {
        if (one == null) return;
        left = one.transform.localPosition;
        size = one.transform.localScale;
    }
}
