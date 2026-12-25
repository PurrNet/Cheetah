using PurrNet.Cheetah;
using UnityEngine;

// With zero-param `[On<Events.Spawned>] void OnSpawned()`, a local `e` no longer conflicts: PCS0584 is said
public class Counter : SimulatedIdentity
{
    public int count;

    [On<Events.Spawned>]
    void Start() // expect: PCS0584
    {
        int e = 3;
        count = e;
    }
}
