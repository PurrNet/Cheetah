using PurrNet.Cheetah;
using UnityEngine;

// A crate: the package's PurrRigidbody and Unity's BoxCollider are the simulation's body, so players and bullets push
// it about.
public class Crate : SimulatedIdentity
{
    public Vector3 home;

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned e) => home = transform.position;
}
