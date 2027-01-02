// A [ShouldPredict] method that asks the match's physics: rays and overlaps only read it

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Watchers", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Watcher());

    [On<Events.PlayerJoined>]
    static void Joined(Events.PlayerJoined joined) => Spawn(new Hero { who = joined.player });
}
