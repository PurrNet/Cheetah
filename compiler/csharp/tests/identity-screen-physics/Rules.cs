// A ray through the player's pointer, cast into the scene's physics:
// the ray is a field of the owner's input, worked out by Unity's camera on the
// owner's machine, and the query is the simulation's, run with the Box3D package on what the ray says. The scene of
// compiler/tests/e2e/identity_screen_physics_run_test.c, which ticks the Purr this folder lowers to:
//
// - the floor, 40 by 40 meters, its top at y 0.5;
// - a ledge, 2 by 1 by 2 meters about (5, 1, 0), its top at y 1.5, with a Target on it.
//
// Each player who joins gets a Picker, which casts the ray its owner points.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A ray through the pointer", tickRate = 50, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Target(), new Body { type = BodyType.Static, position = new float3(5, 1, 0) }, new Box { size = new float3(2, 1, 2) },
            new Transform { localPosition = new float3(5, 1, 0) });
    }

    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Picker(), new Owner { player = joined.player });
    }
}
