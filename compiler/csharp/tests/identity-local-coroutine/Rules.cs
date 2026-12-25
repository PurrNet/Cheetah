// The scene: one Gun.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Gun());
    }
}
