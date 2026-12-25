// Events: sent to the world or to an entity, handled by the match and shown by each machine. Written in C#.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Events", tickRate = 30, maxPlayers = 1)]

public struct Ball : IComponent
{
    public float2 position;
    public float2 velocity;
    [Default(3)] public int health;
    [Local] public float flash;  // This machine's: how long a hit still shows
    [Local] public float2 shown; // Where, how big and in which color this machine shows it: its host engine reads them
    [Local] public float radius;
    [Local] public Color shade;
}

public struct Hit : IEvent { public int damage; }    // Sent to a ball
public struct Bounced : IEvent { public float2 at; } // Sent to the world, only for what's shown

public struct Main : IScene { }

// Local handlers show what happened, on each machine, and never change the match.
public struct Spark
{
    public float2 position;
    public float2 velocity;
    public float age;
    public Color color; // Fainter as it ages
}

[Local]
public struct Fx : ISingleton { public List<Spark> sparks; }

// How this machine looks at the arena. Its views say where from, and its host engine shows that on a screen whose
// size it sets here: the pointer's position is a place on that screen.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
    [Default(640f, 480f)] public float2 screen;
}

public static class EventSystems
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ball { position = new float2(-1, 0.5f), velocity = new float2(1.6f, 1.1f) });
        Spawn(new Ball { position = new float2(0.8f, -0.4f), velocity = new float2(-1.2f, 1.5f) });
        Spawn(new Ball { position = new float2(0, 1), velocity = new float2(0.9f, -1.7f) });
    }

    [Simulate]
    static void Fly(ref Ball ball, in Time time)
    {
        ball.position += ball.velocity * time.dt;
        if (Math.Abs(ball.position.x) > 1.5f)
        {
            ball.position.x = Math.Sign(ball.position.x) * 1.5f;
            ball.velocity.x = -ball.velocity.x;
            Send(new Bounced { at = ball.position });
        }
        if (Math.Abs(ball.position.y) > 1.5f)
        {
            ball.position.y = Math.Sign(ball.position.y) * 1.5f;
            ball.velocity.y = -ball.velocity.y;
            Send(new Bounced { at = ball.position });
        }
    }

    // A tap pokes a ball, and the match answers with an event sent to it.
    [Command, With<Ball>]
    static void Poke([Sender] PlayerID sender, Entity entity)
    {
        entity.Send(new Hit { damage = 1 });
    }

    // The match's handler changes the match, at the end of the tick...
    [On<Hit>]
    static void TakeHit(Hit hit, ref Ball ball, Entity entity)
    {
        ball.health -= hit.damage;
        if (ball.health <= 0) entity.Destroy();
    }

    // ...and another ball takes the place of one that's gone.
    [On<Events.Destroyed>]
    static void Replace(Events.Destroyed destroyed, in Ball ball)
    {
        Spawn(new Ball { velocity = new float2(-ball.velocity.y, ball.velocity.x) });
    }

    [On<Hit>, Local]
    static void ShowHit(Hit hit, ref Ball ball)
    {
        ball.flash = 0.25f; // A local field of the ball that was hit
    }

    [On<Bounced>, Local]
    static void ShowBounce(Bounced bounced, ref Fx fx)
    {
        for (var i = 0; i < 6; i++)
            fx.sparks.Add(new Spark { position = bounced.at, velocity = new float2(Math.Cos(i * 1.05f), Math.Sin(i * 1.05f)) });
    }

    // The ball as it was when it went, though it's gone by the frame.
    [On<Events.Destroyed>, Local]
    static void Burst(Events.Destroyed destroyed, in Ball ball, ref Fx fx)
    {
        for (var i = 0; i < 24; i++)
            fx.sparks.Add(new Spark { position = ball.position, velocity = new float2(Math.Cos(i * 0.26f), Math.Sin(i * 0.26f)) * (1 + i % 3) });
    }

    // A place on the screen, as the devices give it (y up), in the world.
    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Arena(ref Camera camera)
    {
        camera.center = new float2(0, 0.15f);
        camera.size = 2.3f;
    }

    [View, Native]
    static void Balls(ref Ball ball, in Devices devices, in Camera camera, Entity entity)
    {
        ball.flash = Math.Max(0, ball.flash - Frame.dt);
        var pointer = ToWorld(camera, devices.pointer.position);
        if (devices.pointer.press.down && Math.Distance(pointer, ball.position) < 0.45f) entity.Poke();
        ball.shown = ball.position;
        ball.radius = 0.14f + ball.health * 0.07f;
        ball.shade = ball.flash > 0 ? Color.white : new Color(0.98f, 0.75f, 0.14f);
    }

    [View, Native]
    static void Sparks(ref Fx fx)
    {
        var i = 0;
        while (i < fx.sparks.Count)
        {
            var spark = fx.sparks[i];
            spark.age += Frame.dt;
            if (spark.age >= 0.5f)
            {
                fx.sparks.RemoveAt(i);
                continue;
            }
            spark.position += spark.velocity * Frame.dt;
            spark.color = new Color(1, 0.9f, 0.5f, 1 - spark.age * 2);
            fx.sparks[i] = spark;
            i++;
        }
    }
}
