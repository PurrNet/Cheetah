// The scene of compiler/tests/e2e/identity_touched2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and checks what each class heard of its touches, in Unity's words (identity-touched, in 2D:
// `Touched2D`, `Parted2D`):
//
// - the floor, 40 by 1 meters, its top at y 0, tagged Ground, with no Transform, as the build leaves scenery;
// - a crate, a meter wide, dropped with its bottom 2.5 meters over the floor, which lands and stays;
// - a pebble, a quarter of a meter round and of no class, dropped 2.25 meters over the crate, which lands on its top
//   once the crate is still;
// - a coin, a trigger half a meter wide about (5, 2), which gives what comes into it a meter a second along x;
// - a ball, a quarter of a meter round, tagged Player, dropped from (5, 4), which falls through the coin onto the
//   floor.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "2D touches in Unity's words, run", tickRate = 50, maxPlayers = 1)]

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
    }
}
