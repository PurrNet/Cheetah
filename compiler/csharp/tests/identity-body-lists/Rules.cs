// The scene of compiler/tests/e2e/identity_body_lists_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package. Nothing is pulled by gravity, and nothing touches but the crate that flies into the Updraft:
//
// - a Magnet at the origin, with no body (Magnet.cs, the corpus's);
// - Scrap, a crate a meter across of a kilogram at (3, 0, 0), tagged Metal as it wakes (Scrap.cs), and a plain crate of
//   a kilogram at (0, 3, 0), untagged, both in the Magnet's reach;
// - an Updraft, a trigger 4 meters across at (0, 0, 20) (Updraft.cs), and a crate of a kilogram at (0, 0, 15) flying
//   into it at 5 m/s along z;
// - a Census, with no body (Census.cs);
// - a Gust, with no body and no wind (Gust.cs).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody kept in a list, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // Scrap before the Magnet: the tag Scrap gives itself in its Awake is added at the end of the tick's queue, and a
        // Start of an entity spawned before Scrap runs ahead of it, where in
        // Unity every Awake's tag is there for every Start
        Spawn(new Scrap(), new Body { gravityScale = 0, position = new float3(3, 0, 0), mass = 1 }, new Box());
        Spawn(new Magnet());
        Spawn(new Body { gravityScale = 0, position = new float3(0, 3, 0), mass = 1 }, new Box());
        Spawn(new Updraft(), new Body { type = BodyType.Static, position = new float3(0, 0, 20) }, new Box { size = new float3(4, 4, 4), sensor = true });
        Spawn(new Body { gravityScale = 0, position = new float3(0, 0, 15), velocity = new float3(0, 0, 5), mass = 1 }, new Box());
        Spawn(new Census());
        Spawn(new Gust());
    }
}
