using PurrNet.Cheetah;
using UnityEngine;

// Destroyed later by no time at all: at the end of the tick that asks, as `Destroy(gameObject)` is
public class Spark : SimulatedIdentity
{
    public int age;

    [Simulate] public void OnTick()
    {
        age += 1;
        if (age == 3) Destroy(gameObject, 0);
    }
}
