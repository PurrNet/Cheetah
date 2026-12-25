// A class that finds its own kind: LINQ over FindAll of the class the code is in, or of a class it derives from, with no
// lambda to name the row.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        for (int i = 0; i < 3; i++)
            Spawn(new Enemy());
        Spawn(new Boss());
    }
}
