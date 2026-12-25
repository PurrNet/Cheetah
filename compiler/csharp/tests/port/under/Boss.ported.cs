using PurrNet.Cheetah;
using UnityEngine;

// An enemy with more health, which heals as it starts.
public class Boss : Enemy
{
    [On<Events.Spawned>]
    void OnSpawned()
    {
        health = 50;
    }
}
