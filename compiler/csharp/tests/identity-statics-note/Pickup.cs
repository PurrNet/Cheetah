using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Pickup : SimulatedIdentity
{
    public int worth = 5;
    public int seen;

    // system (mut Pickup pickup, World world, GameManagerStatics gameManagerStatics): across threads
    [Simulate]
    void Look()
    {
        if (GameManager.Instance == null) return; // if (!world.Has<GameManager>(gameManagerStatics.Instance)) return;
        seen = GameManager.Instance.score;        // world.Get<GameManager>(gameManagerStatics.Instance).score
    }

    // system (Pickup pickup, mut World world, GameManagerStatics gameManagerStatics): on one thread, the call at the one the static names
    [Simulate]
    void Give() => GameManager.Instance.AddScore(worth);   // GameManager_AddScore(pickup.worth) at gameManagerStatics.Instance; // expect: PCS0938
}
