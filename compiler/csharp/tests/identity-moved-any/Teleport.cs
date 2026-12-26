// Code that comes by an object in a way no field and no class says: any object there is may be moved, "movesFound" and
// "scalesFound" (Lowerer.Unity.Physics.Moved.cs; identity-moved-who has the ways that are known).

using PurrNet.Cheetah;
using UnityEngine;

public class Teleport : SimulatedIdentity
{
    public Transform exit;

    [Simulate]
    void Take()
    {
        var player = GameObject.FindWithTag("Player");
        if (player == null)
            return;
        Transform moved = player.transform;
        moved.position = exit.position; // expect: PCS0903 PCS0938
        moved.parent = null;
    }
}
