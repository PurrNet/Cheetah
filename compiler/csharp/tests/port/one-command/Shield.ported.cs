using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Shield : SimulatedIdentity
{
    public Fighter owner;

    // A button's: raises its owner's guard
    [Command]
    public void Raise([Sender] PlayerID sender = default)
    {
        owner.Guard(5);
    }
}
