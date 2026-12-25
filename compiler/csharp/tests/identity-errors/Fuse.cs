using System;
using PurrNet.Cheetah;
using UnityEngine;

// An entity a Spawn made is there once the tick ends, whatever name it is reached by (Spawner.cs)
public partial class Fuse : SimulatedIdentity
{
    public int left = 3;
    public event Action Blew;

    [Simulate]
    void Burn()
    {
        left -= 1;
        if (left == 0)
            Blew?.Invoke(); // expect: PCS0920 PCS0936
    }
}
