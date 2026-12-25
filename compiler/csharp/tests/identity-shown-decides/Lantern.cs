// `Lamp` (Lamp.cs) with one method more, which writes `ceiling`: the raise that was shown once is kept true.
using System;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Lantern : SimulatedIdentity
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
        Framed?.Invoke(ceiling); // expect: PCS0921
    }

    [On<Widened>]
    void OnWidened(Widened widened) => ceiling = widened.to;
}
