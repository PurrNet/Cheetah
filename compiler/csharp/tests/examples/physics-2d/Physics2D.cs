// Physics in 2D with the Box2D package, written in C#. Box2D's types are its package's, which purr.txt gives purr-cs
// (`--purr`): `using PurrNet.Cheetah.Game.Box2D;` is Purr's `using Box2D;`.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Physics in 2D", maxPlayers = 1)]

public struct Crate : IComponent { }
public struct Ball : IComponent { public int ticks; }
public struct Tally : ISingleton { public int touches; }

public struct Main : IScene { }

[With<Crate>]
public struct CrateRow : IRow
{
    public Entity entity;
    public Body body;
}

// A box as a view saw it.
public struct SeenBox
{
    public float2 position;
    public float2 size;
    public float angle;
}

// A ball has a spoke, from its middle to its edge, to show how it's turned.
public struct SeenBall
{
    public float2 position;
    public float radius;
    public float2 spoke;
}

// Where this machine looks: the engine the game runs in points its own camera there.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size;                           // Half the height it shows, in the world's units
    [Default(1280f, 720f)] public float2 pixels; // Its picture's size, which the engine sets
}

// What this machine shows: the views fill it every frame, for the engine to draw.
[Local]
public struct Picture : ISingleton
{
    public List<SeenBox> walls;
    public List<SeenBox> crates;
    public List<SeenBall> balls;
    public string hud;
}

public static class Physics2D
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Build(Events.EarlySpawned spawned)
    {
        // Bodies that never move: the floor and two walls, a box on each.
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(11, 1) });
        Spawn(new Body { type = BodyType.Static, position = new float2(-4.8f, 6) }, new Box { size = new float2(1, 12) });
        Spawn(new Body { type = BodyType.Static, position = new float2(4.8f, 6) }, new Box { size = new float2(1, 12) });
        // Three stacks of crates. A body is dynamic unless it says otherwise.
        for (var i = 0; i < 12; i++)
            Spawn(new Body { position = new float2(-2.5f + 2.5f * (i / 4), 0.5f + i % 4) }, new Box(), new Crate());
    }

    // What a tap asks of the match.
    [Command]
    static void Drop(float2 at, [Sender] PlayerID sender)
    {
        Spawn(new Body { position = at }, new Circle { radius = 0.3f, bounce = 0.5f }, new Ball());
    }

    // Code moves a body by writing its component: the next step pushes it, once.
    [Command, With<Crate>]
    static void Kick(ref Body body, [Sender] PlayerID sender)
    {
        body.impulse = new float2(2, 7);
    }

    // A ball goes after ten seconds, and its body with it.
    [Simulate]
    static void Expire(ref Ball ball, in Time time, Entity entity)
    {
        ball.ticks += 1;
        if (ball.ticks > 10 * time.tickRate) entity.Destroy();
    }

    // Sent to a body when it starts touching another.
    [On<Events.Touched2D>, With<Ball>]
    static void Count(Events.Touched2D touched, ref Tally tally)
    {
        tally.touches += 1;
    }

    // A device's position, counted in pixels from the bottom left, as the place in the world the camera shows there.
    static float2 ToWorld(float2 position, in Camera camera)
    {
        var half = camera.pixels * 0.5f;
        return camera.center + (position - half) / half.y * camera.size;
    }

    [View, Native]
    static void Play(in Devices devices, Query<CrateRow> crates, ref Camera camera, ref Picture picture)
    {
        camera.center = new float2(0, 4.5f);
        camera.size = 5;
        // A new picture every frame: the views after this one add to it.
        picture.walls.Clear();
        picture.crates.Clear();
        picture.balls.Clear();
        if (!devices.pointer.press.down) return;
        // A tap on a crate kicks it, and a tap anywhere else drops a ball there.
        var at = ToWorld(devices.pointer.position, camera);
        var kicked = false;
        foreach (var crate in crates)
        {
            if (kicked || Math.Distance(at, crate.body.position) > 0.5f) continue;
            crate.entity.Kick();
            kicked = true;
        }
        if (!kicked) PurrCommands.Drop(at);
    }

    // A view sees a body where the last step left it, blended between ticks.
    [View, Native, Without<Crate>]
    static void Walls(in Body body, in Box box, ref Picture picture)
    {
        picture.walls.Add(new SeenBox { position = body.position, size = box.size });
    }

    [View, Native, With<Crate>]
    static void Crates(in Body body, in Box box, ref Picture picture)
    {
        picture.crates.Add(new SeenBox { position = body.position, size = box.size, angle = body.angle });
    }

    [View, Native]
    static void Balls(in Body body, in Circle circle, ref Picture picture)
    {
        var spoke = new float2(Math.Cos(body.angle), Math.Sin(body.angle)) * circle.radius;
        picture.balls.Add(new SeenBall { position = body.position, radius = circle.radius, spoke = spoke });
    }

    [View, Native]
    static void Hud(in Tally tally, ref Picture picture)
    {
        picture.hud = $"Balls touched something {tally.touches} times";
    }
}
