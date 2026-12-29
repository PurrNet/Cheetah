// What the scene makes: the Rink, as the build writes it (objects.tprefab)
using PurrNet.Cheetah;
using UnityEngine;

public class Level : SimulatedIdentity
{
    public GameObject court;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(court);
}
