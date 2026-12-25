// The scene of the test of loops over what is found that wait: four foes, the third of which destroys itself in its
// first tick, a scout, a sweeper that asks the scout, a herald, a finder that writes Unity's own spelling, and a
/// lookout whose coroutines wait first, and a squint whose don't.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Found waits", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // One line makes the four, so a loop finds them in the order they were made: entities that different lines
        // make in one tick come in an order of the lines' own
        for (int rank = 1; rank <= 4; rank++)
            Spawn(new Foe { rank = rank, mortal = rank == 3 });
        var scout = Spawn(new Scout());
        Spawn(new Sweeper { scout = scout.GetComponent<Scout>() });
        Spawn(new Herald());
        Spawn(new Finder());
        Spawn(new Lookout());
        Spawn(new Squint());
    }
}
