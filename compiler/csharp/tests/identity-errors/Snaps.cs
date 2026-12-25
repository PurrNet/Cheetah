using PurrNet.Cheetah;
using UnityEngine;

public class Snaps : SimulatedIdentity
{
    public int snapped;

    void OnJointBreak() // expect: PCS0909
    {
        snapped += 1; // expect: PCS0506
    }
}
