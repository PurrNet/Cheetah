// The scene of compiler/tests/e2e/identity_touches2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments say. A floor 10 m across whose top is at nothing, on the Default
// layer (Box2D's category 1); a Grounder, a crate a meter across resting on it at (0, 0.5); a Pool, a trigger 0.4 m
// across at (0.4, 0.5) on the Water layer (4: category 16), over the crate's right side and above the floor.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's 2D touch questions, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(10, 1) });
        Spawn(new Grounder(), new Body { position = new float2(0, 0.5f) }, new Box());
        Spawn(new Pool(), new Body { type = BodyType.Static, position = new float2(0.4f, 0.5f) }, new Box { size = new float2(0.4f, 0.4f), sensor = true },
            new CollisionFilter { category = 16 });
    }
}
