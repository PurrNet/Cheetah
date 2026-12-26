using PurrNet.Cheetah;
using Transform = PurrNet.Cheetah.Builtins.Transform;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Player(), new Transform());
        Spawn(new Walker(), new Transform());
        Spawn(new Door(), new Transform());
        Spawn(new Lever(), new Transform());
        Spawn(new Crane(), new Transform());
        Spawn(new Gun(), new Transform());
        Spawn(new Badge(), new Transform());
        Spawn(new Reader(), new Transform());
    }
}
