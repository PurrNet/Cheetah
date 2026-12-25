// A class under Vessel with a View and no raise of its own: Vessel's raise is kept true on a flask as on a vessel.
using UnityEngine;
using PurrNet.Cheetah;

public struct Shaken : IEvent { }

public partial class Flask : Vessel
{
    public int shakes;
    public AudioSource slosh;

    [On<Shaken>] void Shake(Shaken shaken)
    {
        shakes += 1;
        View(() => slosh.Play());
    }
}
