using PurrNet.Cheetah;
using Transform = PurrNet.Cheetah.Builtins.Transform;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Teleport(), new Transform());
        Spawn(new Shrinker(), new Transform());
    }
}
