// The scene: a Pusher, a crate of a kilogram at the origin, which nothing pulls by gravity. What is pinned is the
// lowering, compiled with the Box3D package.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A push over the step under the match's time scale", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Pusher(), new Body { gravityScale = 0, mass = 1 }, new Box());
    }
}
