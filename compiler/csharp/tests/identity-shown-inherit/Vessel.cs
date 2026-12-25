// A class with a raise kept true and a View, and a class under it with its own of each (Kettle.cs): an object of the
// class below runs both classes' lines, and the pass over its class finds a change of a field either follows.
using System;
using UnityEngine;
using PurrNet.Cheetah;

public struct Poured : IEvent { public int amount; }

public partial class Vessel : SimulatedIdentity
{
    public int fill;
    public int max = 10;
    public AudioSource splash;
    public event Action<int, int> OnFill;

    [On<Poured>] void Pour(Poured poured)
    {
        fill += poured.amount;
        View(() => splash.Play());
        OnFill?.Invoke(fill, max);                  // kept true from fill // expect: PCS0921
    }
}
