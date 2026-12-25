// The scene of the test of coroutines that reach another entity: two foes, one of which destroys itself, and a
// burner that names both.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Coroutine reach", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var foe = Spawn(new Foe());
        var doomed = Spawn(new Foe { mortal = true });
        Spawn(new Burner { target = foe.GetComponent<Foe>(), doomed = doomed.GetComponent<Foe>() });
    }
}
