using PurrNet.Cheetah;
using UnityEngine;

public class Heard : SimulatedIdentity
{
    public int snapped;

    [On<Events.EarlySpawned>]
    void OnJointBreak(Events.EarlySpawned spawned) => snapped += 1; // expect: PCS0519
}
