// What the examples in examples.md name and don't show: the game's input, an
// event, a tag, a query's row, a singleton, the scene, and one of each identity made so every method has an entity.
// The examples themselves are the other files of this folder, a class each, text for text
// (the test compares them).

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Note examples", tickRate = 30, maxPlayers = 2)]

public struct Controls : IInput
{
    public Vector2 move;

    void Sample(in Devices devices)
    {
        if (devices.keyboard.d.pressed) move.x += 1;
        if (devices.keyboard.a.pressed) move.x -= 1;
    }
}

public struct Hit : IEvent { public int damage; }
public struct Fighter : IComponent { }
public struct Arena : ISingleton { public Vector3 center; [Default(100f)] public float radius; }
public struct Main : IScene { }

public struct Placed : IRow
{
    public Entity entity;
    public Transform transform;
}

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { velocity = new Vector2(160, 120) }, new Ball(), new Transform());
        var hurt = Spawn(new Health(), new Clickable(), new Poisoned(), new Fighter(), new Transform());
        var body = Spawn(new Body(), new Transform());
        Spawn(new Turret { target = hurt.GetComponent<Health>(), power = 2 });
        Spawn(new Chaser { target = body.GetComponent<Body>(), speed = 3 }, new Transform());
    }
}
