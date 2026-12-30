using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "StateReach", tickRate = 60)]

public struct Main : IScene { }

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e)
    {
        Spawn(new Wolf());
    }
}
