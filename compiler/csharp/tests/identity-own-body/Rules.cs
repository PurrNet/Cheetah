using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Own body", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

// As the bake makes them: an object with a PurrRigidbody, a collider alone, a CharacterController, and none of them
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var boxed = Spawn(new Holder(), new Marked(), new Body { mass = 3, gravityScale = 0 }, new Box());
        var scenery = Spawn(new Holder(), new Marked(), new Body { type = BodyType.Static, position = new float3(10, 0, 0) }, new ColliderOnly(), new Box());
        var character = Spawn(new Holder(), new Marked(), new Transform { localPosition = new float3(20, 0, 0) },
            new Body { type = BodyType.Kinematic, position = new float3(20, 0, 0) }, new ColliderOnly(), new Capsule(), new CharacterController(), new CollisionFilter());
        var bare = Spawn(new Holder(), new Marked());
        Spawn(new Watcher { boxed = boxed.GetComponent<Holder>(), scenery = scenery.GetComponent<Holder>(), character = character.GetComponent<Holder>(), bare = bare.GetComponent<Holder>() });
    }
}
