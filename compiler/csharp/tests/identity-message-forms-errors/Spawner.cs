using PurrNet.Cheetah;
using UnityEngine;

// Unity's messages marked, whose forms run as they do: each is said, with its form (`[On<Events.Spawned>] void OnSpawned()`,
// a tick's `[Simulate] void OnTick()`)
public class Spawner : SimulatedIdentity
{
    public int made;

    [On<Events.Spawned>]
    void Start() // expect: PCS0584
    {
        made = 1;
    }

    [Simulate]
    void Update() // expect: PCS0584
    {
        made += 1;
    }

    [On<Events.Destroyed>]
    void OnDestroy() => made = -1; // expect: PCS0584
}
