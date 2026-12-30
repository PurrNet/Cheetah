using PurrNet.Cheetah;

namespace Game;

public struct Main : IScene { }

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned spawned)
    {
        Match.Spawn(new Order());
        Match.Spawn(new Named());
    }
}
