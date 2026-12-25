// Physics in 3D with the Box3D package, written in C#. Box3D's types and functions are its package's, which purr.txt
// gives purr-cs (`--purr`): `using PurrNet.Cheetah.Game.Box3D;` is Purr's `using Box3D;`.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Physics in 3D", maxPlayers = 1)]

public struct Crate : IComponent { }
public struct Ball : IComponent { }

public struct Main : IScene { }

// A crate and a ball as a view saw them.
public struct SeenCrate
{
    public float3 position;
    public float3 size;
    public quaternion rotation;
}

public struct SeenBall
{
    public float3 position;
    public float radius;
}

// Where this machine looks from: the engine the game runs in places its own camera there.
[Local]
public struct Camera : ISingleton
{
    public float3 position;
    public quaternion rotation;
    public float fov;                            // The angle it shows from bottom to top, in degrees
    [Default(1280f, 720f)] public float2 pixels; // Its picture's size, which the engine sets
}

// What this machine shows: the views fill it every frame, for the engine to draw.
[Local]
public struct Picture : ISingleton
{
    public List<SeenCrate> crates;
    public List<SeenBall> balls;
    public string hud;
}

public static class Physics3D
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Build(Events.EarlySpawned spawned)
    {
        // A body that never moves: the floor, a box.
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(12, 1, 12) });
        // A wall of crates, five wide and four high. A body is dynamic unless it says otherwise.
        for (var i = 0; i < 20; i++)
            Spawn(new Body { position = new float3(-2.2f + 1.1f * (i % 5), 0.5f + i / 5, 0) }, new Box(), new Crate());
    }

    // What a tap asks of the match.
    [Command]
    static void Throw(float3 from, float3 towards, [Sender] PlayerID sender)
    {
        Spawn(new Body { position = from, velocity = towards * 30 }, new Sphere { radius = 0.35f, density = 2000 }, new Ball());
    }

    // What falls off the floor goes, and its body with it.
    [Simulate]
    static void Fall(in Body body, Entity entity)
    {
        if (body.position.y < -10) entity.Destroy();
    }

    // The way the camera sees through a device's position, counted in pixels from the bottom left.
    static float3 Through(float2 position, in Camera camera)
    {
        var half = camera.pixels * 0.5f;
        var across = (position - half) / half.y * Math.Tan(Math.Radians(camera.fov) * 0.5f);
        return Math.Normalize(Math.Rotate(camera.rotation, new float3(across.x, across.y, 1)));
    }

    [View, Native]
    static void Look(in Devices devices, ref Camera camera, ref Picture picture)
    {
        camera.position = new float3(0, 5, -10);
        camera.rotation = quaternion.Euler(new float3(0.34f, 0, 0));
        camera.fov = 50;
        // A new picture every frame: the views after this one add to it.
        picture.crates.Clear();
        picture.balls.Clear();
        if (!devices.pointer.press.down) return;
        // A tap throws a ball from the camera, through the pixel it's on.
        PurrCommands.Throw(camera.position, Through(devices.pointer.position, camera));
    }

    // A view sees a body where the last step left it, blended between ticks.
    [View, Native, With<Crate>]
    static void Crates(in Body body, in Box box, ref Picture picture)
    {
        picture.crates.Add(new SeenCrate { position = body.position, size = box.size, rotation = body.rotation });
    }

    [View, Native]
    static void Balls(in Body body, in Sphere sphere, ref Picture picture)
    {
        picture.balls.Add(new SeenBall { position = body.position, radius = sphere.radius });
    }

    // After the views that fill the picture.
    [View, Native]
    static void Hud(ref Picture picture)
    {
        picture.hud = $"Tap to throw a ball: {picture.balls.Count} in play, {picture.crates.Count} crates";
    }
}
