// The scene of compiler/tests/e2e/identity_nulls_reached_run_test.c: an Asker with no body, whose `crate` and `wheel` are
// two entities beside it, and whose `other` is itself. Nothing is pulled by gravity.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Null, of what isn't a class", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var crate = Spawn(new Thing(), new Body { gravityScale = 0, position = new float3(3, 0, 0), mass = 4 }, new Box { density = 4 },
                          new Transform { localPosition = new float3(3, 0, 0) });
        var car = Spawn(new Body { gravityScale = 0, position = new float3(9, 0, 0), mass = 4 }, new Box { density = 4 });
        var wheel = Spawn(new Thing(), new Part { of = car }, new Wheel { steerAngle = 10 }, new Transform { localPosition = new float3(9, 0, 0) });
        Spawn(new Asker { box = crate.GetComponent<Thing>(), rim = wheel.GetComponent<Thing>() }, new Transform());
    }
}
