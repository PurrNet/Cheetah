using PurrNet.Cheetah;
using UnityEngine;

// An unmarked `Start` that changes what the simulation owns and turns its object off: written in its form, which waits
// until the object is first on as `Start` does
public class Fades : SimulatedIdentity
{
    public int left;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        left = 3;
        gameObject.SetActive(false);
    }
}
