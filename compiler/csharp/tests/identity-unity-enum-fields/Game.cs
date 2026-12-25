using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity enum fields", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Crate { locks = RigidbodyConstraints2D.FreezePositionX | RigidbodyConstraints2D.FreezeRotation });
}
