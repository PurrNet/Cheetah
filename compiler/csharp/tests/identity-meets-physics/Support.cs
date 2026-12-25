// Where Unity's Physics queries meet Unity's `Input` and the other forms:
// a property with
// code, a coroutine, a method asked for with `Invoke`, a chain from a query, and a method handed the physics and the
// owner's devices together. The lowering and purrc's compile alone: nothing runs this game.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Meets physics", tickRate = 50, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    // A floor, a crate on it, and a Meeter nobody owns over them
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Crate(), new Body { type = BodyType.Static, position = new float3(0, 1, 0) }, new Box { size = new float3(1, 1, 1) },
            new Transform { localPosition = new float3(0, 1, 0) });
        Spawn(new Meeter(), new Transform { localPosition = new float3(0, 3, 0) });
    }

    // ...and a player's own, whose keys `Push` reads
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Meeter(), new Transform { localPosition = new float3(2, 3, 0) }, new Owner { player = joined.player });
    }
}
