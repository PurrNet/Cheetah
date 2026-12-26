using PurrNet.Cheetah;
using UnityEngine;

// Counts the ticks it is on
public class Blade : SimulatedIdentity
{
    public int swung;

    [Simulate]
    void Swing() => swung += 1;
}
