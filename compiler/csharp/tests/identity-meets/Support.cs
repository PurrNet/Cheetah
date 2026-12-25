// The scene of the test of where step 3b's forms (the game's data classes, statics and registries, tags and Unity's
// searches) meet step 3c's (.NET's collections, constructors, properties with code, chains, loops that wait): three
// walkers of hp 1, 2 and 3, a stall and a watch. This game is run: purrc_e2e_identity_meets compiles what it lowers
// to and compares what each method leaves with what the C# says (compiler/tests/e2e/identity_meets_test.c).

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Meets", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // One line makes the three, so a loop finds them in the order they were made
        for (int hp = 1; hp <= 3; hp++)
            Spawn(new Walker { hp = hp });
        Spawn(new Stall());
        Spawn(new Watch());
    }
}
