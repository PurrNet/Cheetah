using PurrNet.Cheetah;
using UnityEngine;

public class Counted : SimulatedIdentity
{
    public int snapped;

    [On<Events.JointBroke>]
    void OnJointBreak(int breakForce) => snapped += breakForce; // expect: PCS0519
}
