// An array of bodies looped by its index with one statement in the loop's body, each element pushed: the push is
// written inside the loop, where the loop names the element's entity (references-more's last piece). The run test's
// Gust has no wind, so it pushes nothing: what is pinned is its lowering.

using PurrNet.Cheetah;
using UnityEngine;

public class Gust : SimulatedIdentity
{
    public Vector3 wind;
    PurrRigidbody[] bodies;

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        bodies = FindObjectsOfType<PurrRigidbody>();
    }

    [Simulate]
    void FixedUpdate()
    {
        for (int i = 0; i < bodies.Length; i++) bodies[i].AddForce(wind); // expect: PCS0938
    }
}
