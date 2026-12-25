// The scene of compiler/tests/e2e/identity_lookups_handed_run_test.c: a Wearer with a Shield of 100, and one with none.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A component looked up and handed to a method that changes it, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Wearer(), new Shield { hp = 100 });
        Spawn(new Wearer());
    }
}
