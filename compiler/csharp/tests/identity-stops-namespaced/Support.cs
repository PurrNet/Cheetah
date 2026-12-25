// The scene: a lantern and the snuffer that stops it

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Namespaced stops", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var lantern = Spawn(new Lights.Lantern());
        Spawn(new Hands.Snuffer { lantern = lantern.GetComponent<Lights.Lantern>() });
    }
}
