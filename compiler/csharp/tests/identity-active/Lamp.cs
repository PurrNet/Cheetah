using PurrNet.Cheetah;
using UnityEngine;

// An object a field names, turned off and on every other tick; its own [Simulate] method runs while it is on.
public class Lamp : SimulatedIdentity
{
    public int lit;

    [Simulate]
    void Glow() => lit += 1;
}
