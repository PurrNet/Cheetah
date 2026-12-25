// Rings on its first two ticks, handing how many times it has rung.

using System;
using PurrNet.Cheetah;

public partial class Bell : SimulatedIdentity
{
    public int rung;
    public event Action<int> Rang;

    [Simulate]
    void Ring()
    {
        if (rung >= 2) return;
        rung += 1;
        Rang?.Invoke(rung); // expect: PCS0920 PCS0936
    }
}
