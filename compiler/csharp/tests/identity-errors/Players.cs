// What PurrNet has of a player that the simulation doesn't keep: a simulated PlayerID is
// the player's place in the match, the same on every machine, and PurrNet's id of it, whether it is a bot and
// PurrNet's server are this machine's to read.
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Chair : SimulatedIdentity
{
    public PlayerID owner;
    public bool bot, server;
    public long number;

    [Command]
    public void Sit([Sender] PlayerID sender = default)
    {
        number = (long)(ulong)sender.id;        // expect: PCS0586
        bot = sender.isBot;                     // expect: PCS0586
        server = sender.isServer;               // expect: PCS0586
        if (sender == PlayerID.Server)          // expect: PCS0586
            owner = default;
        owner = new PlayerID(3, false);         // expect: PCS0586
        var none = PlayerID.GetNullable(owner); // expect: PCS0586
    }
}
