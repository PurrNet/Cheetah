using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Cards : SimulatedIdentity
{
    public Fighter owner;
    public int inHand = 5;
    public int discarded;

    public void DiscardAll()
    {
        discarded += inHand;
        inHand = 0;
    }

    // A button's: a card played, paid from its owner's energy
    [Command]
    public void Play([Sender] PlayerID sender = default)
    {
        if (inHand == 0)
            return;
        inHand--;
        owner.Spend(1);
    }
}
