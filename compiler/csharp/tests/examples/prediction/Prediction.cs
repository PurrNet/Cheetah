// Predicted and confirmed: where this machine predicts a body is, and where the server has confirmed it. Written
// in C#.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Predicted and confirmed", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { } // The match's own scene: one machine hosts it, the others join

public struct Body : IComponent
{
    [Position] public float2 position; // Shown gliding to where a correction put it
    public Color color;
    [Local] public float2 predicted; // Where this machine shows its disc and its ring, which its host engine reads
    [Local] public float2 confirmed;
    [Local] public bool mine;        // Whether it's this machine's player's, to say "you" above it
}

public struct Roster : ISingleton
{
    public Dictionary<PlayerID, Entity> bodies;
    public int arrivals;
}

// Where this machine's pointer is in the arena, which its input sends.
[Local]
public struct Aim : ISingleton
{
    public float2 world;
    public bool moved;
}

// How this machine looks at the arena. Its views say where from, and its host engine shows that on a screen whose
// size it sets here: the pointer's position is a place on that screen.
[Local]
public struct Camera : ISingleton
{
    public float2 center;
    public float size; // Half the height of the world it shows
    [Default(640f, 480f)] public float2 screen;
}

// The line this machine shows about its connection.
[Local]
public struct Hud : ISingleton
{
    public string status;
}

public struct Steer : IInput
{
    // A place, not something a player does: what another machine guesses of it stays
    [Absolute, Clamp(-3, 3)] public float2 target;
    [Absolute] public bool steering;

    void Sample(in Devices devices, in Aim aim)
    {
        target = aim.world;
        steering = aim.moved; // Not before the pointer ever moved on this machine
    }
}

public static class PredictionExample
{
    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined, ref Roster roster)
    {
        var first = roster.arrivals % 2 == 0;
        roster.arrivals += 1;
        roster.bodies[joined.player] = Spawn(
            new Body { position = new float2(first ? -1 : 1, 0), color = first ? new Color(0.98f, 0.75f, 0.14f) : new Color(0.18f, 0.83f, 0.75f) },
            new Owner { player = joined.player });
    }

    [On<Events.PlayerLeft>]
    static void Depart(Events.PlayerLeft left, ref Roster roster)
    {
        roster.bodies[left.player].Destroy(); // expect: PCS0918 PCS0938
        roster.bodies.Remove(left.player);
    }

    // Each body walks to where its owner points, on every machine alike.
    [Simulate]
    static void Follow(in Steer steer, ref Body body, in Time time)
    {
        if (!steer.steering) return;
        var way = steer.target - body.position;
        var step = 2.5f * time.dt;
        body.position += Math.Length(way) > step ? Math.Normalize(way) * step : way;
    }

    // A place on the screen, as the devices give it (y up), in the world.
    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Point(in Devices devices, ref Aim aim, ref Camera camera)
    {
        camera.center = new float2(0, 0.3f);
        camera.size = 2.4f;
        aim.world = ToWorld(camera, devices.pointer.position);
        if (Math.LengthSq(devices.pointer.delta) > 0) aim.moved = true;
    }

    // The ring: where the server has confirmed the body is. It trails what this
    // machine predicts by as far as the machine runs ahead of the server.
    [View, Native]
    static void Confirmed([Verified] in Body server, ref Body body)
    {
        body.confirmed = server.position;
    }

    // The disc: the world as this machine predicts it. Its own input applies at
    // once, and the other player's is guessed from the last one that arrived.
    [View, Native]
    static void Predicted(ref Body body)
    {
        body.predicted = body.position;
        body.mine = false;
    }

    // After Predicted, which ran for these too.
    [View, Native, WithOwnership]
    static void Mine(ref Body body)
    {
        body.mine = true;
    }

    [View, Native]
    static void Connection(in Session session, ref Hud hud)
    {
        hud.status = session.server ? "This machine runs the server" : $"{session.ping} ms round trip to the server";
    }
}
