using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// The points, and what the shop's button spends them on.
public class Score : SimulatedIdentity
{
    public int points;
    public int bought;

    public void Add(int amount)
    {
        points += amount;
    }

    // The shop's button calls this
    [Command]
    public void Buy([Sender] PlayerID sender = default)
    {
        if (points >= 3)
        {
            points -= 3;
            bought += 1;
        }
    }
}
