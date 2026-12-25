// The scene: a barrel, a bullet, a turret and a crate.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Effects", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Barrel());
        Spawn(new Bullet());
        Spawn(new Turret());
        Spawn(new Crate());
    }
}
