using PurrNet.Cheetah;
using UnityEngine;

// A script is turned off in a statement of its own, at the end of the tick, and only by the simulation's code that
// changes the match (tests/identity-active-enabled has the kinds that are)
public class Dimmer : SimulatedIdentity
{
    public Dimmer other;
    public bool was;

    [Simulate]
    void Flip()
    {
        enabled ^= true; // expect: PCS0510
        was = (other.enabled = false) == was; // expect: PCS0510
    }

    [View]
    void Shown() => other.enabled = false; // expect: PCS0553
}
