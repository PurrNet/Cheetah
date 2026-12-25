using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Coin : SimulatedIdentity
{
    public static int Collected;                  // one value for the match: a field of the singleton CoinStatics
    public int worth = 1;
    public int life = 3;

    // system (mut Coin coin, mut CoinStatics coinStatics): across threads, what the coins add being added after them
    [Simulate]
    void Tick()
    {
        life--;
        if (life > 0) return;
        Collected += worth;                       // coinStatics.Collected += coin.worth;
        Destroy(gameObject);
    }
}
