using PurrNet.Cheetah;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Match.Spawn(new Lane());
        Match.Spawn(new Runner());
    }
}
