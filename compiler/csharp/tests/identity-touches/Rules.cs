// The scene of compiler/tests/e2e/identity_touches_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and checks what each class's messages heard:
//
// - the floor, 40 by 1 by 40 meters, its top at y 0, with a Floor on it;
// - a crate, a meter wide, dropped with its bottom 2.5 meters over the floor, which lands and stays;
// - a pebble, a quarter of a meter round and of no class, dropped 2.25 meters over the crate, which lands on its top
//   once the crate is still;
// - a coin, a trigger half a meter wide about (5, 2, 0);
// - a ball, a quarter of a meter round, dropped from (5, 4, 0), which falls through the coin onto the floor;
// - a bell, a box a meter wide dropped at (-5, 3, 0), which rings as it lands, on this machine alone.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's collision and trigger messages, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Crate(), new Body { position = new float3(0, 3, 0) }, new Box());
        Spawn(new Body { position = new float3(0, 6, 0) }, new Sphere { radius = 0.25f });
        Spawn(new Coin(), new Body { type = BodyType.Static, position = new float3(5, 2, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f), sensor = true });
        Spawn(new Ball(), new Body { position = new float3(5, 4, 0) }, new Sphere { radius = 0.25f });
        Spawn(new Bell(), new Body { position = new float3(-5, 3, 0) }, new Box());
    }
}
