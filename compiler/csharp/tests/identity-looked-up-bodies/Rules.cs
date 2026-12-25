using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Looked up", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

// One with a body, and one with none
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Loose(), new Body(), new Box(), new Wheel());
        Spawn(new Loose());
        Spawn(new Helped(), new Body(), new Box());
    }
}
