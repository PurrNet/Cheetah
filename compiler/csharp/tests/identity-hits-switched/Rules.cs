// The scene of compiler/tests/e2e/identity_hits_switched_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package, the glue unity.json adds a game whose code may make a child collider with a script a trigger
// ("partsSwitchedSource"), and what the bake writes on it (e2e/identity_hits_switched_marks.purr): a floor whose top is
// at y 0, a Zone, a trigger with no body of its own, and a Hiker dropped through it with a solid Boot under it.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A child collider made a trigger and solid again, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ground(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Body { type = BodyType.Static, position = new float3(0, 2, 0) }, new Box { size = new float3(2, 0.5f, 2), sensor = true });
        var hiker = Spawn(new Hiker(), new Body { position = new float3(0, 4, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f) });
        Spawn(new Boot(), new Part { of = hiker }, new Box { size = new float3(1, 0.2f, 1), offset = new float3(0, -0.4f, 0) }, new CollisionFilter { category = 1, mask = 0x1FFFFFFFF });
    }
}
