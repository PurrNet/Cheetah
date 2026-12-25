// The scene of compiler/tests/e2e/identity_colliders_enabled_run_test.c, which ticks the Purr this folder lowers to
// with the Box3D package and holds the numbers each class's comments work out:
//
// - the floor, 40 by 40 meters, its top at y -1, on the Default layer, static;
// - a Switcher, a static box a meter across about the origin (its top at y 0.5), on Default, whose code turns its
//   collider off and on;
// - a crate, a dynamic box 0.4 meters across, resting on the Switcher (its middle at y 0.7), with no code: it falls
//   through to the floor once the Switcher's collider is off, and rests there with its middle at y -0.8, a tenth of a
//   meter under the Switcher;
// - a Looker at (0.4, 5, 0), with no body, which looks down past the crate through the Switcher onto the floor.
//
// Each collider is in the category of its layer, as the build bakes one, and its mask every layer and bit 32, the
// queries': the matrix of a folder's C# is Unity's default, every layer meeting every other.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's colliders turned off from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var onDefault = new CollisionFilter { category = 1, mask = 0x1FFFFFFFFL };
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -1.5f, 0) }, new Box { size = new float3(40, 1, 40) }, onDefault);
        Spawn(new Switcher(), new Body { type = BodyType.Static }, new Box { size = new float3(1, 1, 1) }, onDefault);
        Spawn(new Crate(), new Body { type = BodyType.Dynamic, position = new float3(0, 0.7f, 0) }, new Box { size = new float3(0.4f, 0.4f, 0.4f) }, onDefault);
        Spawn(new Looker(), new Transform { localPosition = new float3(0.4f, 5, 0) });
    }
}
