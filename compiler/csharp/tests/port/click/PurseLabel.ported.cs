using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

// The purse's label, and the button that gives a coin back
public partial class PurseLabel : SimulatedIdentity
{
    public Text label;

    [Simulate]
    void OnTick()
    {
        View(() => label.text = "Coins: " + Purse.Coins);
    }

    [Command]
    public void GiveBack([Sender] PlayerID sender = default)
    {
        Purse.Coins += 1;
    }
}
