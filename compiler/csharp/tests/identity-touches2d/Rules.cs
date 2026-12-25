// The scene of compiler/tests/e2e/identity_touches2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and checks what each class's 2D messages heard (identity-touches, in 2D):
//
// - the floor, 40 by 1 meters, its top at y 0, with a Floor on it and no Transform, as the build leaves scenery;
// - a crate, a meter wide, dropped with its bottom 2.5 meters over the floor, which lands and stays;
// - a pebble, a quarter of a meter round and of no class, dropped 2.25 meters over the crate, which lands on its top
//   once the crate is still;
// - a coin, a trigger half a meter wide about (5, 2);
// - a ball, a quarter of a meter round, dropped from (5, 4), which falls through the coin onto the floor;
// - a bell, a box a meter wide dropped at (-5, 3), which rings as it lands, on this machine alone.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's 2D collision and trigger messages, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) });
        Spawn(new Crate(), new Body { position = new float2(0, 3) }, new Box());
        Spawn(new Body { position = new float2(0, 6) }, new Circle { radius = 0.25f });
        Spawn(new Coin(), new Body { type = BodyType.Static, position = new float2(5, 2) }, new Box { size = new float2(0.5f, 0.5f), sensor = true });
        Spawn(new Ball(), new Body { position = new float2(5, 4) }, new Circle { radius = 0.25f });
        Spawn(new Bell(), new Body { position = new float2(-5, 3) }, new Box());
    }
}
