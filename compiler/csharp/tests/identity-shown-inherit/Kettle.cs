// The class under Vessel: a raise kept true of its own field, and one that follows a field of the class above too.
using System;
using UnityEngine;
using PurrNet.Cheetah;

public struct Heated : IEvent { public float by; }

public partial class Kettle : Vessel
{
    public float heat;
    public AudioSource whistle;
    public event Action<float> OnHeat;
    public event Action<int, float> OnBoil;

    [On<Heated>] void Heat(Heated heated)
    {
        heat += heated.by;
        View(() => whistle.Play());
        OnHeat?.Invoke(heat);                       // kept true from heat // expect: PCS0921
        OnBoil?.Invoke(fill, heat);                 // ...and from the class above's fill // expect: PCS0921
    }
}
