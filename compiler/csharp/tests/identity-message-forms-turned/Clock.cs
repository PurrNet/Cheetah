using PurrNet.Cheetah;
using UnityEngine;

public class Clock : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Update() { ticks += 1; } // expect: PCS0584

    // `OnDestroy` runs only for an object that has been on, and so does its form: said
    [On<Events.Destroyed>]
    void OnDestroy() { ticks = -1; } // expect: PCS0584
}
