// A sign that only needs to know it fell: its handler of JointBroke reads nothing of it, as Unity's OnJointBreak may
// take nothing.

using PurrNet.Cheetah;
using UnityEngine;

public class Sign : SimulatedIdentity
{
    public bool fallen;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j) => fallen = true;
}
