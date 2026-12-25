// The scene: a bell, a gong and a chime, each a body with a box. What is pinned is the lowering, compiled with the
// Box3D package.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Touches heard under any name on the fixed step's side", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Bell(), new Body { mass = 1 }, new Box());
        Spawn(new Gong(), new Body { mass = 1 }, new Box());
        Spawn(new Chime(), new Body { mass = 1 }, new Box());
    }
}
