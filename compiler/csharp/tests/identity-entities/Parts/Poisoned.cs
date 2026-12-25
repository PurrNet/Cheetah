using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

// No fields: it only marks an entity, and its method runs for the entities marked
public class Poisoned : SimulatedIdentity
{
    // system Poisoned_Sicken(mut Health health, with Poisoned)
    [Simulate]
    void Sicken(Health health)
    {
        health.value -= 1;
        if (health.value <= 0) Destroy(gameObject);
    }
}
