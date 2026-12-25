using PurrNet.Cheetah;
using UnityEngine;

// The one track, kept in a static as Unity's singletons are: Mover's Update reads it, so Runner's `base.Update()`
// is handed its statics as Update is
public class Track : SimulatedIdentity
{
    public static Track Instance;
    public int lap = 4;

    [On<Events.EarlySpawned>]
    void Awake() => Instance = this;
}
