// The scene of compiler/tests/e2e/data_states_reach_run_test.c, which ticks the Purr this folder lowers to with the Box3D
// package: a floor whose top is at y 0, a cat on it at x 0, sheep at x 3 and x 8, and a shepherd.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What a state reaches of its object", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) }, new CollisionFilter { category = 1 });
        var cat = Spawn(new Cat(), new Stomach(), new Transform { localPosition = new float3(0, 1, 0) }).GetComponent<Cat>();
        Spawn(new Sheep(), new Transform { localPosition = new float3(8, 1, 0) });
        Spawn(new Sheep(), new Transform { localPosition = new float3(3, 1, 0) });
        Spawn(new Shepherd { cat = cat }, new Transform { localPosition = new float3(0, 1, 5) });
    }
}
