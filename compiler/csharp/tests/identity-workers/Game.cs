// The game this folder's class runs in: one chunk, dug once.
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Chunk()).Send(new Dug { x = 2 });
        Spawn(new Crate { kind = 1 });
    }
}
