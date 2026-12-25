// The scene: a seeker that names a Health and a spare that names nothing.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Missed", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var prey = Spawn(new Health()).GetComponent<Health>();
        Spawn(new Seeker { target = prey });
    }
}
