// The scene of compiler/tests/e2e/identity_colliders2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments work out. A class that turns its own collider has a
// CollisionFilter on its object, as the build gives one (unity_physics2d.inc). Scenery, a collider with no Rigidbody2D,
// is a static body, as the build makes one.
//
// - two Diers, each a box a meter wide whose bottom is on a floor's top, pulled by gravity: at (0, 0), which dies on its
//   tenth tick, and at (5, 0), on its sixtieth;
// - a Blinker, a static box at (10, 0);
// - a Lookout, with no body and no collider;
// - three Ghosts, each a box a meter wide over a floor: at (15, 0), standing on its floor, made a trigger on its tenth
//   tick; at (25, 2), a trigger falling toward its floor, made solid on its fifth; and at (35, -0.5), a trigger with no
//   gravity, half in its floor, made solid (and given gravity) on its sixth;
// - a Feeler, a static trigger box at (20, 0) of friction 0.2 and bounce 0.5.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Collider2D turned off and on, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Dier { dieAt = 10 }, new Body { position = new float2(0, 0) }, new Box(), new CollisionFilter());
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -1) }, new Box { size = new float2(4, 1) });
        Spawn(new Dier { dieAt = 60 }, new Body { position = new float2(5, 0) }, new Box(), new CollisionFilter());
        Spawn(new Body { type = BodyType.Static, position = new float2(5, -1) }, new Box { size = new float2(4, 1) });

        Spawn(new Blinker(), new Body { type = BodyType.Static, position = new float2(10, 0) }, new Box(), new CollisionFilter());

        Spawn(new Lookout());

        Spawn(new Ghost { turnAt = 10, makeTrigger = true }, new Body { position = new float2(15, 0) }, new Box(), new CollisionFilter());
        Spawn(new Body { type = BodyType.Static, position = new float2(15, -1) }, new Box { size = new float2(4, 1) });
        Spawn(new Ghost { turnAt = 5 }, new Body { position = new float2(25, 2) }, new Box { sensor = true }, new CollisionFilter());
        Spawn(new Body { type = BodyType.Static, position = new float2(25, -1) }, new Box { size = new float2(4, 1) });
        Spawn(new Ghost { turnAt = 6 }, new Body { position = new float2(35, -0.5f), gravityScale = 0 }, new Box { sensor = true }, new CollisionFilter());
        Spawn(new Body { type = BodyType.Static, position = new float2(35, -1) }, new Box { size = new float2(4, 1) });

        Spawn(new Feeler(), new Body { type = BodyType.Static, position = new float2(20, 0) }, new Box { friction = 0.2f, bounce = 0.5f, sensor = true });
    }
}
