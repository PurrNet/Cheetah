// What the scene makes: the Manager and the Manager2D, as the build writes them (objects.tprefab)
using PurrNet.Cheetah;
using UnityEngine;

public class Level : SimulatedIdentity
{
    public GameObject court;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e) => Instantiate(court);
}
