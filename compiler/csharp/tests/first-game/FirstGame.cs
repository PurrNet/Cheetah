// A first game, written in C# the way a Unity developer would: Unity's Vector2, Mathf and Color.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Time = PurrNet.Cheetah.Builtins.Time;

public struct Body : IComponent
{
    [Position] public Vector2 position;
    public Vector2 velocity;
    [Default(20f)] public float radius;
    [Local] public Vector2 shown; // Where this machine shows it and in which color: its host engine reads them
    [Local] public Color shade;
}

public struct Ball : IComponent { }

public struct Controls : IInput
{
    public Vector2 move;

    void Sample(in Devices devices)
    {
        var keys = devices.keyboard;
        if (keys.d.pressed) move.x += 1;
        if (keys.a.pressed) move.x -= 1;
        if (keys.w.pressed) move.y += 1;
        if (keys.s.pressed) move.y -= 1;
    }
}

public struct Main : IScene { }

public static class FirstGame
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) =>
        Spawn(new Body { velocity = new Vector2(160, 120) }, new Ball());

    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined) =>
        Spawn(new Body { radius = 16 }, new Owner { player = joined.player });

    [Simulate, With<Owner>]
    static void Steer(in Controls input, ref Body body) =>
        body.velocity = input.move.normalized * 250;

    [Simulate]
    static void Move(ref Body body, in Time time) =>
        body.position += body.velocity * time.dt;

    [Simulate, With<Ball>]
    static void Bounce(ref Body body)
    {
        if (Mathf.Abs(body.position.x) > 160) body.velocity.x = -body.velocity.x;
        if (Mathf.Abs(body.position.y) > 160) body.velocity.y = -body.velocity.y;
    }

    [View, Native, With<Ball>]
    static void ShowBalls(ref Body body)
    {
        body.shown = body.position;
        body.shade = Color.red;
    }

    [View, Native]
    static void ShowPlayers(ref Body body, in Owner owner, in Session session)
    {
        var color = owner.player == session.player ? Color.yellow : Color.gray;
        body.shown = body.position;
        body.shade = color;
    }
}
