// A class under another whose base's simulated code reads the object's Rigidbody:
// the base's [Simulate] method is lowered for each class, each taking Box3D.Body and the class under it
// calling its own override, and the facts say each class needs Box3D.Body, which the bake makes of the object's
// Rigidbody and the post-processor has Unity require (compiler/cli/tests/unity_assets_test.c,
// unity_simulated_class_under_another_with_the_body_its_base_reads). The plain Update of the class under it reads the
// Rigidbody as plain C# does any, which the post-processor answers from the match's body by the object's entity,
// whatever its class (IdentityWeaver.Bodies.cs). The lowering and purrc's compile alone: nothing runs this game.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Rollers", tickRate = 50, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new FastRoller(), new Body { position = new float3(0, 1, 0) }, new Box { size = new float3(1, 1, 1) });
        Spawn(new Roller(), new Body { position = new float3(2, 1, 0) }, new Box { size = new float3(1, 1, 1) });
    }
}
