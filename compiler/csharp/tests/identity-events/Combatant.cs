using System;
using PurrNet.Cheetah;
using UnityEngine;

// The publisher: two events, one handed the object that died and one the damage taken
public partial class Combatant : SimulatedIdentity
{
    public int hp = 10;
    public int hits;
    public int ownHeard;
    public int seenAfter;

    public event Action<Combatant> Died;
    public event Action<int> Hurt;
    // One list for the match, beside the class's statics: whichever Combatant dies raises it
    public static event Action<int> AnyDied;

    public void TakeDamage(int amount)
    {
        hp -= amount;
        hits += 1;
        // A method of its own, subscribed after the others, and after the Watcher is gone: last in the list, with the
        // Watcher's subscription taken off
        if (hits == 3)
            Died += OnOwnDeath;
        Hurt?.Invoke(amount); // expect: PCS0920 PCS0936
        if (hp <= 0)
        {
            Died?.Invoke(this); // expect: PCS0920 PCS0936
            AnyDied?.Invoke(hits); // expect: PCS0920 PCS0936
            // The lines after the raise see what the methods it called changed
            seenAfter = TurnManager.Order;
        }
    }

    public void OnOwnDeath(Combatant me)
    {
        ownHeard += 1;
        TurnManager.Order = TurnManager.Order * 10 + 9;
    }
}
