// What the scene makes: the yard, as the build writes it (yard.tprefab)
using PurrNet.Cheetah;
using UnityEngine;

public class Level : SimulatedIdentity
{
    public GameObject yard;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(yard);
}
