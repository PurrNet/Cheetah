using PurrNet.Cheetah;
using UnityEngine;

// `Awake` and `OnEnable`: each is said, with its own form, `OnEnable`'s the [On<T>] method of `Enabled`,
// which runs after `Awake`'s as Unity's does
public class Lamp : SimulatedIdentity
{
    public int lit;

    [On<Events.EarlySpawned>]
    void Awake() { lit = 1; } // expect: PCS0584

    [On<Events.Enabled>]
    void OnEnable() { lit += 1; } // expect: PCS0584
}
