using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Looked up 2D", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

// One with a body, and one with none
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Loose2D(), new Body(), new Box(), new Weight());
        Spawn(new Loose2D());
    }
}
