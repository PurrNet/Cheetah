using PurrNet.Cheetah;
using UnityEngine;

// The coins the match has to spend, one more each second
public class Purse : SimulatedIdentity
{
    public static int Coins = 10;
    float saved;

    [Simulate]
    void OnTick()
    {
        saved += Match.deltaTime;
        if (saved >= 1f)
        {
            saved -= 1f;
            Coins += 1;
        }
    }
}
