// The scene of compiler/tests/e2e/identity_explosions_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds each body's speed and spin to what Unity's formulas give. No
// body falls (a gravity scale of 0) and nothing touches:
//
// - a Barrel at the origin, a static ball half a meter across, whose code blows up on its tenth tick (Barrel.cs);
// - a crate a meter across of a kilogram at (-3, -1.5, 0), and one of 2 kilograms at (0, 0, -4), near it;
// - a Charge at (100, 0, 0), the same, which blows up on its twentieth tick as the corpus's barrel does (Charge.cs);
// - a crate of a kilogram at (103, 0, 0), near it;
// - a Spinner, a box a meter across of a kilogram at (0, 0, 50), whose code pushes it at points of its own and reads
//   how fast they go (Spinner.cs);
// - a Weigher, a box a meter across with a ball a meter across 2 m above it, one body, at (0, 0, -50), whose code
//   reads where its weight is centered and the nearest point of its bounds, and is then held and turned (Weigher.cs).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody blown up and pushed at a point, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { public int number; }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Barrel(), new Body { type = BodyType.Static, position = new float3(0, 0, 0) }, new Sphere { radius = 0.25f });
        Spawn(new Crate { number = 1 }, new Body { position = new float3(-3, -1.5f, 0), gravityScale = 0, mass = 1 }, new Box());
        Spawn(new Crate { number = 2 }, new Body { position = new float3(0, 0, -4), gravityScale = 0, mass = 2 }, new Box());
        Spawn(new Charge(), new Body { type = BodyType.Static, position = new float3(100, 0, 0) }, new Sphere { radius = 0.25f });
        Spawn(new Crate { number = 3 }, new Body { position = new float3(103, 0, 0), gravityScale = 0, mass = 1 }, new Box());
        Spawn(new Spinner(), new Body { position = new float3(0, 0, 50), gravityScale = 0, mass = 1 }, new Box());
        Spawn(new Weigher(), new Body { position = new float3(0, 0, -50), gravityScale = 0 }, new Target(), new Box(), new Sphere { offset = new float3(0, 2, 0) });
    }
}
