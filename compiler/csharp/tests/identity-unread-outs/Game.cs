// `out` declarations no line reads: each is `out _`, which purrc takes without a
// word, where a named local would be one it says is never used. One that is read keeps its name.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unread", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Looker());
}
