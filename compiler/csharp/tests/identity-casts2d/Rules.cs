// The scene of compiler/tests/e2e/identity_casts2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what Caster's comments say. A Caster, a kinematic body at the origin with a box a meter across
// 0.3 over it and a circle half a meter across at (2, 0.3), a part of it as a collider on an object under a
// Rigidbody2D's is; to their right, each 4 meters tall: a trigger 0.2 wide at 3.5, a wall 0.2 wide on layer 2 at 4,
// water 0.1 wide on layer 4 at 4.2, and a wall a meter wide at 5.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's casts of a collider, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var caster = Spawn(new Caster(), new Body { type = BodyType.Kinematic }, new Box { offset = new float2(0, 0.3f) });
        Spawn(new Part { of = caster }, new Circle { radius = 0.25f, offset = new float2(2, 0.3f) });
        Spawn(new Body { type = BodyType.Static, position = new float2(3.5f, 0) }, new Box { size = new float2(0.2f, 4), sensor = true });
        Spawn(new Body { type = BodyType.Static, position = new float2(4, 0) }, new Box { size = new float2(0.2f, 4) }, new CollisionFilter { category = 4 });
        Spawn(new Body { type = BodyType.Static, position = new float2(4.2f, 0) }, new Box { size = new float2(0.1f, 4) }, new CollisionFilter { category = 16 });
        Spawn(new Body { type = BodyType.Static, position = new float2(5, 0) }, new Box { size = new float2(1, 4) });
    }
}
