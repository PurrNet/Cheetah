using System;
using PurrNet.Cheetah;
using UnityEngine;

// Rings every tick, handing the tick
public partial class Bell : SimulatedIdentity
{
    public int ticks;
    public event Action<int> Rang;

    [Simulate]
    void Ring()
    {
        ticks++;
        Rang?.Invoke(ticks); // expect: PCS0923 PCS0936
    }
}
