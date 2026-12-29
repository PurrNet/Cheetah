// What a player's object can't be asked in simulated code, and where [Sender] doesn't go.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public class Shop : SimulatedIdentity
{
    public int sold;

    [Command]
    public void Other([Sender] Player buyer = null)
    {
        buyer = null; // expect: PCS0015
        if (buyer == null) sold++;
    }

    [Command]
    public void Number([Sender] int buyer = 0) => sold++; // expect: PCS0027

    [Command]
    public void Object([Sender] Transform buyer = null) => sold++; // expect: PCS0027

    [Simulate]
    void Look()
    {
        if (Player.TryGetLocal(out var mine)) sold++; // expect: PCS0587
        if (Match.TryGetLocalPlayer<Player>(out var me)) sold++; // expect: PCS0587
        if (Match.TryGetPlayer<SimulatedIdentity>(owner, out var any)) sold++; // expect: PCS0504
    }

    [Simulate]
    void Sent([Sender] Player buyer) => sold++; // expect: PCS0027

    [Simulate]
    void SentId([Sender] PlayerID buyer) => sold++; // expect: PCS0027

    [View]
    void Show()
    {
        if (Player.TryGetLocal(out var mine)) Debug.Log(mine.coins);
        Debug.Log(Player.allPlayers.Length);
    }
}
