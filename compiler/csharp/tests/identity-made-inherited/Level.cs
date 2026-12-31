// What the scene makes: the Hill, which has the Cave
using PurrNet.Cheetah;
using UnityEngine;

public class Level : SimulatedIdentity
{
    public GameObject hill;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned() => Instantiate(hill);
}
