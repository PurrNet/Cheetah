// A player in simulated C# is PurrNet's PlayerID: the simulation keeps one in a field,
// compares two (`==`, `Equals`) and keys a Dictionary by one. What PurrNet has of the player beyond that (its id on
// the network, whether it is a bot) is this machine's to read: a View's lambda is handed the player, and a [View]
// method reads the field, each as the player PurrNet has. (The harness runs no game, where no place has a player: the
// line it plays reads PurrNet's default, id 0.)
using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public partial class Seat : SimulatedIdentity
{
    public PlayerID owner;
    public int taken;
    public Dictionary<PlayerID, int> turns;
    public Text label;

    [Command]
    public void Take([Sender] PlayerID sender = default)
    {
        if (owner == default)
            owner = sender;
        if (owner.Equals(sender) && owner != default)
            taken++;
        turns[sender] = taken;
        View(() => label.text = sender.isBot ? "a bot" : "player " + sender.id);   // this machine's: PurrNet's own
    }

    [Command]
    public void Leave([Sender] PlayerID sender = default)
    {
        if (owner != sender) return;
        owner = default;                                                           // no player
        turns.Remove(sender);
    }

    [View] void Show() => label.enabled = !owner.isServer;                         // this machine's, each frame
}
