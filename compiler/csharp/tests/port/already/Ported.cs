using PurrNet.Cheetah;
using UnityEngine;

public class Ported : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Update()
    {
        ticks += 1;
    }
}
