// A player's stick with a blade for each pose, each a child object whose collider is part of the player's body, as the
// bake makes one (Part { of }): the player's code turns one off and the other on through plain GameObject fields, and
// the one that's off leaves the body, as Unity takes a child's collider out of the Rigidbody above it. What lies on
// it falls, and hears no exit, as none of Unity's 3D physics does. compiler/tests/e2e/identity_active_parts_test.c ticks
// the Purr this lowers to.
//
// - the player, a kinematic body at (0, 2, 0) with a box of its own; its `up` blade 3 meters along x and `down` 6;
// - a puck a quarter of a meter across on each blade, and a floor whose top is at y 0.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active parts", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        var player = Spawn(new Player(), new Body { type = BodyType.Kinematic, position = new float3(0, 2, 0) }, new Box());
        Spawn(new Blade { player = player.GetComponent<Player>(), up = true }, new Part { of = player }, new Box { offset = new float3(3, 0, 0) });
        Spawn(new Blade { player = player.GetComponent<Player>() }, new Part { of = player }, new Box { offset = new float3(6, 0, 0) });
        Spawn(new Puck(), new Body { position = new float3(3, 2.625f, 0) }, new Box { size = new float3(0.25f, 0.25f, 0.25f) });
        Spawn(new Puck(), new Body { position = new float3(6, 2.625f, 0) }, new Box { size = new float3(0.25f, 0.25f, 0.25f) });
    }
}
