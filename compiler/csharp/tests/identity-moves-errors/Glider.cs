// A class whose Rigidbody is turned to a place over a step (MoveRotation), which needs the Box3D package's target beside
// the body, spawned by code with the body alone: the advice names the target in full, as the package's namespace is
// none a game's file uses, so the line it says to write compiles (and the IDE's fix adds it so).

using PurrNet.Cheetah;
using UnityEngine;

public class Glider : SimulatedIdentity
{
    [Simulate]
    void Glide()
    {
        var rb = GetComponent<PurrRigidbody>();
        rb.MoveRotation(rb.rotation * Quaternion.Euler(0, 1, 0));
    }

    [Simulate]
    void Launch() => Spawn(new Glider(), new PurrNet.Cheetah.Game.Box3D.Body()); // expect: PCS0505
}
