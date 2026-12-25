// The scene: one Keeper.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Keeper());
    }
}
