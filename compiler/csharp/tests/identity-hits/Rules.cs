// The scene of compiler/tests/e2e/identity_hits_run_test.c, which ticks the Purr this folder lowers to with the Box3D
// package, the glue unity.json adds a game with a script on a child collider's object ("partsSource"), and what the bake
// writes on such a part (e2e/identity_hits_marks.purr), and checks what each class's messages heard. Each class on a
// child collider's object is a part of the body above it, as the bake makes one (Part { of }), its box where the
// child's collider is.
//
// - the floor, 40 by 1 by 40 meters, its top at y 0;
// - a Carrier, a kinematic body at (0, 1, 0) with a box of its own, and its Hitbox, a trigger 3 meters along x;
// - an enemy with Health, a ball dropped from (3, 4, 0) through the Hitbox onto the floor;
// - a Walker, a body with a box of its own dropped at (10, 2, 0), and its GroundSensor, a trigger under it, which
//   lands, is thrown up on its 80th tick and lands again;
// - a second walker at (20, 4, 0) with no class, and its Feet, a solid box under it, which falls through a Zone (a
//   trigger with no body of its own) and lands on the floor.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A script on a child collider's object, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });

        var carrier = Spawn(new Carrier(), new Body { type = BodyType.Kinematic, position = new float3(0, 1, 0) }, new Box { size = new float3(1, 0.5f, 1) });
        Spawn(new Hitbox(), new Part { of = carrier }, new Box { size = new float3(1, 0.5f, 1), offset = new float3(3, 0, 0), sensor = true });
        Spawn(new Health(), new Body { position = new float3(3, 4, 0) }, new Sphere { radius = 0.25f });

        var walker = Spawn(new Walker(), new Body { position = new float3(10, 2, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f) });
        Spawn(new GroundSensor(), new Part { of = walker }, new Box { size = new float3(0.4f, 0.2f, 0.4f), offset = new float3(0, -0.3f, 0), sensor = true });

        Spawn(new Body { type = BodyType.Static, position = new float3(20, 2, 0) }, new Box { size = new float3(2, 0.5f, 2), sensor = true });
        var second = Spawn(new Body { position = new float3(20, 4, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f) });
        Spawn(new Feet(), new Part { of = second }, new Box { size = new float3(0.4f, 0.2f, 0.4f), offset = new float3(0, -0.4f, 0) });
    }
}
