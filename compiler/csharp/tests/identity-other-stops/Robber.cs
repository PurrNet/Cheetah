using PurrNet.Cheetah;
using UnityEngine;

// Stops its nest's `Inner` by its name, from outside, in its second tick, as the nest of mode 2 does its own: the
// `Inner` in `Outer`'s frame is found by no stop of "Inner" and goes on, and the one `Holder` started by its name ends.
public class Robber : SimulatedIdentity
{
    public Nest nest;
    public int age;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 2) nest.StopCoroutine("Inner"); // expect: PCS0915
        // (A name as text: `nameof` can't name another class's private method)
    }
}
