using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

// A gauge, a dial and the panel their events are wired to in the Inspector (PurrListeners.g.cs)
public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Gauge());
        Spawn(new Dial());
        Spawn(new Panel());
    }
}
