using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// What a client predicts, said by a class's own [ShouldPredict] method, in Godot's words (tests/identity-should-predict has
// every shape of one)
[assembly: Settings(title = "ShouldPredict", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }
public struct Round : ISingleton { public int Number; public bool Over; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Boss());
        Spawn(new Enemy());
        Spawn(new Gem());
        Spawn(new Rocket());
    }

    [On<Events.PlayerJoined>]
    static void Joined(Events.PlayerJoined joined) => Spawn(new Hero { Who = joined.Player }, new Owner { player = joined.Player });
}
