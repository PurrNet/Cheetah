using PurrNet.Cheetah;
using UnityEngine;

// Takes nothing: its form is the name and the event alone
public class Sign : SimulatedIdentity
{
    public bool fallen;

    [On<Events.JointBroke>]
    void OnJointBroke(Events.JointBroke j) => fallen = true;
}
