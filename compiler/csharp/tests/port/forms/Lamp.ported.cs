using PurrNet.Cheetah;
using UnityEngine;

// Lit as it is made and as it is enabled: `Awake` and `OnEnable`, each its own form (`OnEnable`'s of `Enabled`)
public class Lamp : SimulatedIdentity
{
    public int lit;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        lit += 1;
    }

    [On<Events.Enabled>]
    void OnEnabled()
    {
        lit += 10;
    }
}
