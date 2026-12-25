// The scene of compiler/tests/e2e/identity_layers_set2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds the numbers each class's comments work out: identity-layers-set's, in Unity's 2D physics.
// Every body is static, so nothing moves:
//
// - the floor, 40 by 1 meters, its top at y -1, on the Default layer;
// - a Shifter2D, a box a meter across about the origin (its top at y 0.5), on Default until its code sets its layer;
// - a Looker2D at (0, 5), with no body, which looks down through the Shifter2D onto the floor.
//
// A 2D collider on Default, whose row of Physics 2D's matrix meets every layer, has no filter, as the build bakes one
// (Box2D's own is Default's: category 1, every layer): the layer set gives the Shifter2D's one.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's layers set from code in 2D, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -1.5f) }, new Box { size = new float2(40, 1) });
        Spawn(new Shifter2D(), new Body { type = BodyType.Static }, new Box { size = new float2(1, 1) });
        Spawn(new Looker2D(), new Transform { localPosition = new float3(0, 5, 0) });
    }
}
