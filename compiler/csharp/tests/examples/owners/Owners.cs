// Owners: an entity reads its owner's input, and views tell this machine's player's bodies from the rest. Written
// in C# the way a Unity developer would.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Owners", tickRate = 30, maxPlayers = 4)]

public struct Main : IScene { }

public struct Body : IComponent
{
    [Position] public float2 position; // Shown gliding to where a correction put it
    public Color color;
    [Default(2.5f)] public float speed;
    [Local] public float2 shown; // Where this machine shows it and what it says above it: its host engine reads them
    [Local] public string label;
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

// What this machine's player asks for: the host engine's "Trade bodies" button sets `trade`.
[Local]
public struct Menu : ISingleton
{
    public bool trade;
}

public struct Steer : IInput
{
    // A place, not something a player does: what another machine guesses of it stays
    [Absolute, Clamp(-3, 3)] public float2 target;
    [Absolute] public bool steering;

    void Sample(in Devices devices, in Aim aim)
    {
        target = aim.world;
        steering = aim.moved;
    }
}

public static class Owners
{
    // A body nobody owns. It reads the server's input: the machine hosting the match.
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { position = new float2(0, 1.4f), color = new Color(0.64f, 0.64f, 0.68f), speed = 0.8f });
    }

    // Owner ties an entity to a player, so it reads that player's input.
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

    // One system for every body. `steer` is the input of whoever owns the one it runs for.
    [Simulate]
    static void Follow(in Steer steer, ref Body body, in Time time)
    {
        if (!steer.steering) return;
        var way = steer.target - body.position;
        var step = body.speed * time.dt;
        body.position += Math.Length(way) > step ? Math.Normalize(way) * step : way;
    }

    // Owner is a component like any other: writing it hands control over.
    [Command]
    static void Trade(ref Roster roster, [Sender] PlayerID sender)
    {
        PlayerID other = sender;
        foreach (var seat in roster.bodies)
        {
            if (seat.Key != sender) other = seat.Key;
        }
        if (other == sender) return; // Nobody to trade with
        var mine = roster.bodies[sender]; // expect: PCS0918
        var theirs = roster.bodies[other];
        mine.Add(new Owner { player = other }); // expect: PCS0938
        theirs.Add(new Owner { player = sender }); // expect: PCS0938
        roster.bodies[sender] = theirs;
        roster.bodies[other] = mine;
    }

    // A place on the screen, as the devices give it (y up), in the world.
    static float2 ToWorld(in Camera camera, float2 place)
    {
        return camera.center + (place - camera.screen * 0.5f) * (camera.size * 2 / camera.screen.y);
    }

    [View, Native]
    static void Point(in Devices devices, ref Aim aim, ref Camera camera, ref Menu menu)
    {
        camera.center = new float2(0, 0.2f);
        camera.size = 2.4f;
        aim.world = ToWorld(camera, devices.pointer.position);
        if (Math.LengthSq(devices.pointer.delta) > 0) aim.moved = true;
        if (menu.trade) PurrCommands.Trade();
        menu.trade = false;
    }

    // Every body this machine's player doesn't own: the other player's, and nobody's.
    [View, Native, WithoutOwnership]
    static void Others(ref Body body)
    {
        body.shown = body.position;
        body.label = "";
    }

    // After Others, which ran for these too.
    [View, Native, Without<Owner>]
    static void Unowned(ref Body body)
    {
        body.label = "no Owner";
    }

    [View, Native, WithOwnership]
    static void Mine(ref Body body)
    {
        body.shown = body.position;
        body.label = "yours";
    }
}
