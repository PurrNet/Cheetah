// Unity's searches in a property with code: a `get` alone runs as a method does,
// a function handed the query it searches, and a read of the property is the call.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Searched", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Enemy { hp = 4 });
        Spawn(new Hunter());
    }
}
