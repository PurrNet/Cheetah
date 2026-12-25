using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// What a button buys, and whether it could; and a sword sold back, with what is left.
public class Shop : SimulatedIdentity
{
    public int gold = 10;
    public int swords;

    public bool BuySword()
    {
        if (gold < 3)
            return false;
        gold -= 3;
        swords += 1;
        return true;
    }

    [Command]
    public void SellSword([Sender] PlayerID sender = default)
    {
        if (swords == 0)
            return;
        swords -= 1;
        gold += 2;
    }
}
