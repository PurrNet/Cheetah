// Entities: spawned, given a component and rid of it, and destroyed. Written in C# the way a Unity developer would.

using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Entities", tickRate = 30, maxPlayers = 1)]

public struct Ball : IComponent
{
    public float2 position;
    [Default(0.3f)] public float radius;
    [Local] public float size; // How big its health makes it on this machine, and its color: its host engine reads them
    [Local] public Color shade;
}

public struct Health : IComponent
{
    [Default(100)] public int value;
}

public struct Poisoned : IComponent { } // No fields: it only marks an entity

public struct Main : IScene { }

// This machine's side: what the pointer is on, and the counts to show with the line that says them.
[Local]
public struct Pointing : ISingleton
{
    public float2 world;
    public bool down;
    public bool onBall;
    public int balls;
    public int poisoned;
    public string status;
}

// How this machine looks at the balls. Its views say where from, and its host engine shows that on a screen whose
// size it sets here: the pointer's position is a place on that screen.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
    [Default(640f, 480f)] public float2 screen;
}

public static class Entities
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ball { position = new float2(-1.2f, 0.4f) }, new Health());
        Spawn(new Ball { position = new float2(0, -0.3f) }, new Health(), new Poisoned());
        Spawn(new Ball { position = new float2(1.2f, 0.5f) }, new Health());
    }

    // What a tap asks of the match. Views can't change it themselves.
    [Command]
    static void Drop(float2 at, [Sender] PlayerID sender)
    {
        Spawn(new Ball { position = at }, new Health { value = 40 });
    }

    // `entity` is the entity the command was called for. Add and Remove wait for the
    // end of the tick, and so does Destroy.
    [Command, With<Ball>]
    static void Poison([Sender] PlayerID sender, Entity entity) => entity.Add(new Poisoned());

    [Command, With<Ball>]
    static void Cure([Sender] PlayerID sender, Entity entity) => entity.Remove<Poisoned>();

    [Simulate, With<Poisoned>]
    static void Sicken(ref Health health, Entity entity)
    {
        health.value -= 1;
        if (health.value <= 0) entity.Destroy();
    }

    [Simulate, Without<Poisoned>]
    static void Recover(ref Health health)
    {
        health.value = Math.Min(health.value + 1, 100);
    }

    // A place on the screen, as the devices give it (y up), in the world.
    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Begin(in Devices devices, ref Pointing pointing, ref Camera camera)
    {
        camera.center = new float2(0);
        camera.size = 2.2f;
        pointing.world = ToWorld(camera, devices.pointer.position);
        pointing.down = devices.pointer.press.down;
        pointing.onBall = false;
        pointing.balls = 0;
        pointing.poisoned = 0;
    }

    [View, Native, Without<Poisoned>]
    static void Healthy(ref Ball ball, in Health health, ref Pointing pointing)
    {
        ball.size = ball.radius * (0.4f + health.value * 0.006f);
        ball.shade = new Color(0.98f, 0.75f, 0.14f);
        pointing.balls += 1;
        if (Math.Distance(pointing.world, ball.position) > ball.radius) return;
        pointing.onBall = true;
        if (pointing.down) PurrCommands.Poison();
    }

    [View, Native, With<Poisoned>]
    static void Sick(ref Ball ball, in Health health, ref Pointing pointing)
    {
        ball.size = ball.radius * (0.4f + health.value * 0.006f);
        ball.shade = new Color(0.18f, 0.83f, 0.75f);
        pointing.balls += 1;
        pointing.poisoned += 1;
        if (Math.Distance(pointing.world, ball.position) > ball.radius) return;
        pointing.onBall = true;
        if (pointing.down) PurrCommands.Cure();
    }

    [View, Native]
    static void Ground(ref Pointing pointing)
    {
        if (pointing.down && !pointing.onBall) PurrCommands.Drop(pointing.world);
        pointing.status = $"{pointing.balls} entities, {pointing.poisoned} with Poisoned";
    }
}
