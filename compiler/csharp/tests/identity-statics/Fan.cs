// What may be missing, through a static: `?.` on `Instance` is the call or the read where there is one and nothing
// where there is none, and `??=` sets a static reference where it names nothing.

using PurrNet.Cheetah;
using UnityEngine;

public class Fan : SimulatedIdentity
{
    public static Fan First;
    public int best;
    public int cheers;
    public bool first;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e) => First ??= this;                          // if (!world.Has<Fan>(fanStatics.First)) fanStatics.First = this;

    [Simulate] public void OnTick()
    {
        Keeper.Instance?.AddScore(1);                        // An Edit, which does nothing where there is none
        best = Keeper.Instance?.score ?? -1;                 // expect: PCS0902
        first = First == this;
        cheers++;
        Hail(this);
    }

    // ...and from a reference handed on, said to be a Fan's where it is kept
    static void Hail(Fan fan) => First ??= fan;
}
