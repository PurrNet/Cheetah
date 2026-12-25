// The scene of compiler/tests/e2e/identity_colliders_kept_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package and holds the numbers the Trapdoor's comments work out:
//
// - the floor, 40 by 40 meters, its top at y -1, on the Default layer, static;
// - a Trapdoor, a static box a meter across about the origin (its top at y 0.5, its bottom at -0.5), on Default, whose
//   code keeps its collider in a field and makes it a trigger;
// - a crate, a dynamic box 0.4 meters across, resting on the Trapdoor (its middle at y 0.7), with no code: it falls
//   through once the Trapdoor is a trigger, and rests on the floor with its middle at y -0.8, its top a tenth of a
//   meter under the Trapdoor.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's colliders kept in a field and made a trigger from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var onDefault = new CollisionFilter { category = 1, mask = 0x1FFFFFFFFL };
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -1.5f, 0) }, new Box { size = new float3(40, 1, 40) }, onDefault);
        Spawn(new Trapdoor(), new Body { type = BodyType.Static }, new Box { size = new float3(1, 1, 1) }, onDefault);
        Spawn(new Crate(), new Body { type = BodyType.Dynamic, position = new float3(0, 0.7f, 0) }, new Box { size = new float3(0.4f, 0.4f, 0.4f) }, onDefault);
    }
}
