using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Poisoned : SimulatedIdentity
{
    // system (mut Health health, with Poisoned)
    [Simulate]
    void Drain()
    {
        var health = GetComponent<Health>();
        health.value -= 1;
        if (health.value <= 0) Destroy(entity);
    }
}
