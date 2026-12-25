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

    // system (Pickup pickup, mut World world, GameManagerStatics gameManagerStatics): on one thread, an Edit of the one the static names
    [Simulate]
    void Give() => GameManager.Instance.AddScore(worth);   // world.Edit<GameManager>(gameManagerStatics.Instance, Instance) { GameManager_AddScore(Instance, pickup.worth); } // expect: PCS0938
}
