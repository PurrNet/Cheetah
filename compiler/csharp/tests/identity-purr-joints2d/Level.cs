// What the scene makes: the rigs, as the bake writes them (rigs.tprefab), and the plank's prefab turned a quarter
using PurrNet.Cheetah;
using UnityEngine;

public class Level : SimulatedIdentity
{
    public GameObject rigs, turned;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instantiate(rigs);
        Instantiate(turned, new Vector3(60, 8, 0), Quaternion.Euler(0, 0, 90));
    }
}
