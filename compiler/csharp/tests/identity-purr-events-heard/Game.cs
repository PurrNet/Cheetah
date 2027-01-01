using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Rang : IEvent
{
    public int times;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup() => Spawn(new Bell());
}
