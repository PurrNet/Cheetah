using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Door : SimulatedIdentity
{
    public int needs = 3;
    public bool open;

    // system (mut Door door, CoinStatics coinStatics): across threads
    [Simulate]
    void Check() => open = Coin.Collected >= needs;
}
