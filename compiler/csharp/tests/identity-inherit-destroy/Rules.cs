using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Unit { health = 1 });
        Spawn(new Harvester { health = 2, carried = -1 });
        Spawn(new Elite { health = 3, carried = -1, rank = 1 });
    }
}
