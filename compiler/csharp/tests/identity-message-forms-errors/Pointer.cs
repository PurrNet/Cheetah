using PurrNet.Cheetah;
using UnityEngine;

// A filter or an order beside the mark goes with the form as it is: each is said, with its attributes in the form
// (`[Simulate, With<Owner>] void OnTick()`, `[On<Events.Spawned>, After(nameof(Ready))] void OnSpawned()`)
public class Pointer : SimulatedIdentity
{
    public int moved;
    public int ready;

    [Simulate, With<Owner>]
    void Update() // expect: PCS0584
    {
        moved += 1;
    }

    [On<Events.Spawned>, After(nameof(Ready))]
    void Start() // expect: PCS0584
    {
        ready += 1;
    }

    [On<Events.Spawned>]
    public void Ready(Events.Spawned e) { ready = 1; }
}
