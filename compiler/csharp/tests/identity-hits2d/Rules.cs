// The scene of compiler/tests/e2e/identity_hits2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package, the glue unity.json adds a game with a script on a child collider's object ("partsSource"), and what
// the bake writes on such a part (e2e/identity_hits2d_marks.purr), and checks what each class's 2D messages heard
// (identity-hits, in 2D). Each class on a child collider's object is a part of the body above it, as the bake makes one
// (Part { of }), its box where the child's collider is.
//
// - the floor, 40 by 1 meters, its top at y 0;
// - a Carrier, a kinematic body at (0, 1) with a box of its own, and its Hitbox, a trigger 3 meters along x;
// - an enemy with Health, a ball dropped from (3, 4) through the Hitbox onto the floor;
// - a Walker, a body with a box of its own dropped at (10, 2), and its Feet, a solid box under it, which lands, is
//   thrown up on the walker's 80th tick and lands again.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A script on a child 2D collider's object, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) });

        var carrier = Spawn(new Carrier(), new Body { type = BodyType.Kinematic, position = new float2(0, 1) }, new Box { size = new float2(1, 0.5f) });
        Spawn(new Hitbox(), new Part { of = carrier }, new Box { size = new float2(1, 0.5f), offset = new float2(3, 0), sensor = true });
        Spawn(new Health(), new Body { position = new float2(3, 4) }, new Circle { radius = 0.25f });

        var walker = Spawn(new Walker(), new Body { position = new float2(10, 2) }, new Box { size = new float2(0.5f, 0.5f) });
        Spawn(new Feet(), new Part { of = walker }, new Box { size = new float2(0.4f, 0.2f), offset = new float2(0, -0.4f) });
    }
}
