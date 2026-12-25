// The scene of compiler/tests/e2e/identity_filters2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each Sifter's comments say:
//
// - a Sifter (kind 0), a crate a meter across at rest at (0, 0.5) on a floor 10 m across whose top is at nothing, on the
//   Default layer (Box2D's category 1); a wall a meter wide and 2 tall on layer 9 (category 512) against its right side;
//   a trigger 0.4 m across on the Water layer (4: category 16) over its left side;
// - a Sifter (kind 1), a kinematic box a meter across held still at (20, 3), and to its left a trigger 0.2 wide at
//   x 18, a wall 0.2 wide on layer 2 (category 4) at 17 and one on layer 9 at 16, each 4 tall.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's ContactFilter2D, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(10, 1) });
        Spawn(new Sifter { kind = 0 }, new Body { position = new float2(0, 0.5f) }, new Box());
        Spawn(new Body { type = BodyType.Static, position = new float2(1, 1) }, new Box { size = new float2(1, 2) }, new CollisionFilter { category = 512 });
        Spawn(new Body { type = BodyType.Static, position = new float2(-0.4f, 0.5f) }, new Box { size = new float2(0.4f, 0.4f), sensor = true },
            new CollisionFilter { category = 16 });
        Spawn(new Sifter { kind = 1 }, new Body { type = BodyType.Kinematic, position = new float2(20, 3) }, new Box());
        Spawn(new Body { type = BodyType.Static, position = new float2(18, 3) }, new Box { size = new float2(0.2f, 4), sensor = true });
        Spawn(new Body { type = BodyType.Static, position = new float2(17, 3) }, new Box { size = new float2(0.2f, 4) }, new CollisionFilter { category = 4 });
        Spawn(new Body { type = BodyType.Static, position = new float2(16, 3) }, new Box { size = new float2(0.2f, 4) }, new CollisionFilter { category = 512 });
    }
}
