// The scene of compiler/tests/e2e/identity_materials2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments work out. The objects whose code changes their collider have its
// UnityCollider2DShape, as the build gives one (unity_physics2d.inc): compiler/tests/e2e/identity_materials2d_shape.purr
// adds it, as a folder's C# has no scene the build reads. Floors are static boxes four meters wide, their tops at y 0.
//
// - two Skaters, boxes a meter wide on a floor, given 4 meters a second along x at their second tick and a material:
//   at (0, 0.5) on ice, at (10, 0.5) on rubber;
// - a Bouncer at (20, 3), a ball of radius 0.5 over a floor, given a material of no friction and a bounciness of 1;
// - a Wild box at (30, 0.5) on a floor, given NaN, infinities and less than none for its material and its offset;
// - a Lifter at (40, 0), kinematic, its box a meter wide on Offset (0, 0.5), moved to (0, 2.5) at its tenth tick;
// - a Mover at (50, 0), a dynamic body with no gravity, its box on Offset (1, 0), moved to (-1, 0) at its tenth tick;
// - four Shifters at x 60, 70, 80 and 90, a circle, a capsule, a polygon and a segment on static bodies, each moved by
//   (0, 1) at its fifth tick; the polygon's object scaled by 2 (its shape's axes (2, 0) and (0, 2));
// - a Bare box at (100, 0), a body with no gravity, its collider given a material and none by turns;
// - three Combiners at (110, 0.5), (120, 0.5) and (130, 0.5), boxes on a floor, given a material that combines friction by
//   Minimum, by Maximum, and by Minimum and then as Unity's default in one tick.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's 2D materials and offsets from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Skater { onIce = true }, new Body { position = new float2(0, 0.5f) }, new Box { friction = 0.4f });
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1), friction = 0.4f });
        Spawn(new Skater(), new Body { position = new float2(10, 0.5f) }, new Box { friction = 0.4f });
        Spawn(new Body { type = BodyType.Static, position = new float2(10, -0.5f) }, new Box { size = new float2(4, 1), friction = 0.4f });

        Spawn(new Bouncer(), new Body { position = new float2(20, 3) }, new Circle { friction = 0.4f });
        Spawn(new Body { type = BodyType.Static, position = new float2(20, -0.5f) }, new Box { size = new float2(4, 1), friction = 0.4f });

        Spawn(new Wild(), new Body { position = new float2(30, 0.5f) }, new Box { friction = 0.4f });
        Spawn(new Body { type = BodyType.Static, position = new float2(30, -0.5f) }, new Box { size = new float2(4, 1), friction = 0.4f });

        Spawn(new Lifter(), new Body { type = BodyType.Kinematic, position = new float2(40, 0) }, new Box { offset = new float2(0, 0.5f), friction = 0.4f });
        Spawn(new Mover(), new Body { position = new float2(50, 0), gravityScale = 0 }, new Box { offset = new float2(1, 0), friction = 0.4f });

        Spawn(new Shifter(), new Body { type = BodyType.Static, position = new float2(60, 0) }, new Circle { offset = new float2(0.5f, 0), friction = 0.4f });
        Spawn(new Shifter(), new Body { type = BodyType.Static, position = new float2(70, 0) }, new Capsule { a = new float2(0, -0.5f), b = new float2(0, 0.5f), radius = 0.25f, friction = 0.4f });
        Spawn(new Shifter(), new Body { type = BodyType.Static, position = new float2(80, 0) },
            new Polygon { points = new System.Collections.Generic.List<float2> { new float2(-1, -1), new float2(1, -1), new float2(0, 1) }, friction = 0.4f });
        Spawn(new Shifter(), new Body { type = BodyType.Static, position = new float2(90, 0) }, new Segment { a = new float2(-1, 0), b = new float2(1, 0), friction = 0.4f });
        Spawn(new Bare(), new Body { position = new float2(100, 0), gravityScale = 0 }, new Box { friction = 0.9f, bounce = 0.3f });

        Spawn(new Body { type = BodyType.Static, position = new float2(120, -0.5f) }, new Box { size = new float2(28, 1), friction = 0.4f });
        Spawn(new Combiner { mode = UnityEngine.PhysicsMaterialCombine2D.Minimum }, new Body { position = new float2(110, 0.5f) }, new Box { friction = 0.4f });
        Spawn(new Combiner { mode = UnityEngine.PhysicsMaterialCombine2D.Maximum }, new Body { position = new float2(120, 0.5f) }, new Box { friction = 0.4f });
        Spawn(new Combiner { mode = UnityEngine.PhysicsMaterialCombine2D.Minimum, twice = true }, new Body { position = new float2(130, 0.5f) }, new Box { friction = 0.4f });
    }
}
