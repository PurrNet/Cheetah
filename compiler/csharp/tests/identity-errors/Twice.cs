using PurrNet.Cheetah;
using UnityEngine;

public class Twice : SimulatedIdentity
{
    public float held;

    [On<Events.JointBroke>]
    void OnJointBreak(float breakForce, float breakTorque) => held = breakForce + breakTorque; // expect: PCS0519
}
