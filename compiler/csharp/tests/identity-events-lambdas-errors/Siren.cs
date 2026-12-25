using System;
using PurrNet.Cheetah;

public partial class Siren : SimulatedIdentity
{
    public event Action<Siren> Rang;

    [Simulate]
    void Update()
    {
        Rang?.Invoke(this); // expect: PCS0923
    }
}
