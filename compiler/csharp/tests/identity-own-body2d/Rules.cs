using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Own body 2D", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

// As the bake makes them: an object with a PurrRigidbody2D, one whose Body Type is Static, one that's made so, a collider
// alone, and none of them
public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var boxed = Spawn(new Holder(), new Marked(), new Body { linearDamping = 3 }, new OwnBody(), new Box());
        var still = Spawn(new Holder(), new Marked(), new Body { type = BodyType.Static, position = new float2(5, 0), linearDamping = 3 }, new OwnBody(), new Box());
        var stopped = Spawn(new Holder(), new Marked(), new Body { position = new float2(10, 0), linearDamping = 3 }, new OwnBody(), new Box());
        var scenery = Spawn(new Holder(), new Marked(), new Body { type = BodyType.Static, position = new float2(15, 0), linearDamping = 3 }, new ColliderOnly(), new Box());
        var bare = Spawn(new Holder(), new Marked());
        Spawn(new Watcher
        {
            boxed = boxed.GetComponent<Holder>(), still = still.GetComponent<Holder>(), stopped = stopped.GetComponent<Holder>(),
            scenery = scenery.GetComponent<Holder>(), bare = bare.GetComponent<Holder>()
        });
    }
}
