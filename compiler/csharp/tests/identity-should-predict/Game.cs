// What a client predicts, said by a class's own [ShouldPredict] method: each shape it can have (virtual, abstract, an
// interface's, static, in a part of the class), and what ordinary C# its body can say.

using PurrNet;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Filters", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }

public struct Bounty : IComponent { public int coins; }
public struct Round : ISingleton { public int number; public bool over; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Boss { shield = Spawn(new Health()).GetComponent<Health>() });
        Spawn(new Ghost());
        Spawn(new Coin());
        Spawn(new Gem());
        Spawn(new Guard(), new Health());
        Spawn(new Counter());
        Spawn(new Rocket(), new Seeker());
        Spawn(new Rocket(), new Bounty { coins = 20 });
    }

    [On<Events.PlayerJoined>]
    static void Joined(Events.PlayerJoined joined) => Spawn(new Hero { who = joined.player });
}
