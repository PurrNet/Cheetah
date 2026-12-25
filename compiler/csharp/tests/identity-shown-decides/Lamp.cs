// Kept true or shown once is inferred for a C# event the simulation raises, and one fact decides between two raises
// written alike: whether any code of the simulation's writes a field the raise reads. Each hint says which fact
// decided, and what would change it. `Lantern` (Lantern.cs) is this class with one method more: a write of `ceiling`,
// which makes its second raise one that is kept true, and run when the field changes where this one runs when the
// line is passed.
using System;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Lamp : SimulatedIdentity
{
    public int level;
    public int ceiling = 10;
    public event Action<float> Filled;
    public event Action<int> Framed;

    [On<Raised>]
    void OnRaised(Raised raised)
    {
        level += raised.by;
        Filled?.Invoke(level / (float)ceiling); // expect: PCS0921
        Framed?.Invoke(ceiling); // expect: PCS0920
    }
}
