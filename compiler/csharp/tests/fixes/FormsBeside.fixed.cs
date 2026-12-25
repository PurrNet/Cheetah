using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages marked beside a filter or an order, written in the simulation's own forms: the tick's mark leaves
// its list, which keeps the filter; a handler keeps its list as it is
public class FormsBeside : SimulatedIdentity
{
    public float age;
    public int ready;

    [Simulate, With<Owner>]
    void OnTick()
    {
        age += Match.deltaTime;
    }

    [On<Events.Spawned>, After(nameof(Ready))] void OnSpawned() { ready += 1; }

    [On<Events.Spawned>]
    public void Ready(Events.Spawned e) { ready = 1; }
}
