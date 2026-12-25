using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Bodies and wheels as values", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Kept(), new Around(), new Body(), new Box(), new Wheel());
}
