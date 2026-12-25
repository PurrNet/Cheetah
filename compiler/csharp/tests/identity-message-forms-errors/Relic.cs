using PurrNet.Cheetah;
using UnityEngine;

// An attribute beside the mark that the form isn't known to take as it is (one not the simulation's filter or order):
// nothing is said
public class Relic : SimulatedIdentity
{
    public int age;

    [Simulate, System.Obsolete("The clock ticks it")]
    void Update()
    {
        age += 1;
    }
}
