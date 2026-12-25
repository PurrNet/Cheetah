// Scenes: rooms loaded and unloaded, each with what was spawned into it. Written in C#. A list's default has no
// C# 9 spelling ([Default] takes numbers), so this one is written as a project on C# 12 would (csc.rsp): a field
// initializer with a constructor.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Math = PurrNet.Cheetah.Math;
using Scene = PurrNet.Cheetah.Builtins.Scene;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "Scenes", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// A scene's fields are its state. Each loaded Room is an entity with a Room.
public struct Room : IScene
{
    public int slot;
}

public struct Ball : IComponent
{
    public float2 position;
    public float2 velocity;
    public int slot;
    [Local] public float2 shown; // Where this machine shows it, which its host engine reads
}

public struct Slots : ISingleton
{
    public List<Entity> rooms = new List<Entity> { default, default, default };

    public Slots() { }
}

[Local]
public struct Count : ISingleton
{
    public int balls;
    public string total; // The line that says it
}

// This machine's three buttons, one a room. Its host engine reads where each room is and whether it's loaded, to
// say Load or Unload on its button, and sets `pressed` to a button's slot when it's pressed.
[Local]
public struct Panel : ISingleton
{
    [Length(3)] public float2[] centers;
    [Length(3)] public bool[] loaded;
    public int pressed = -1;

    public Panel() { }
}

public static class ScenesExample
{
    static float2 Center(int slot)
    {
        return new float2((slot - 1) * 1.3f, 0);
    }

    [Command]
    static void Toggle(int slot, ref Slots slots, [Sender] PlayerID sender)
    {
        if (slot < 0 || slot > 2) return;
        if (slots.rooms[slot] == default)
            slots.rooms[slot] = Scene.Load(new Room { slot = slot });
        else
        {
            // Unloading destroys the room and every entity spawned into it.
            Scene.Unload(slots.rooms[slot]);
            slots.rooms[slot] = default;
        }
    }

    // Sets each room up as it loads. These spawns join that room.
    [On<Events.EarlySpawned>]
    static void Furnish(Events.EarlySpawned spawned, in Room room)
    {
        for (var i = 0; i < 4; i++)
        {
            Spawn(new Ball { position = Center(room.slot), slot = room.slot,
                             velocity = new float2(Math.Cos(i * 1.9f + room.slot), Math.Sin(i * 1.9f + room.slot)) * 0.9f });
        }
    }

    [Simulate]
    static void Bounce(ref Ball ball, in Time time)
    {
        ball.position += ball.velocity * time.dt;
        var offset = ball.position - Center(ball.slot);
        if (Math.Abs(offset.x) > 0.4f) ball.velocity.x = -Math.Sign(offset.x) * Math.Abs(ball.velocity.x);
        if (Math.Abs(offset.y) > 1) ball.velocity.y = -Math.Sign(offset.y) * Math.Abs(ball.velocity.y);
    }

    [View, Native]
    static void Buttons(in Slots slots, ref Count count, ref Panel panel)
    {
        count.balls = 0;
        for (var slot = 0; slot < 3; slot++)
        {
            var loaded = slots.rooms[slot] != default;
            panel.centers[slot] = Center(slot);
            panel.loaded[slot] = loaded;
            if (panel.pressed == slot) PurrCommands.Toggle(slot);
        }
        panel.pressed = -1;
    }

    [View, Native]
    static void Balls(ref Ball ball, ref Count count)
    {
        ball.shown = ball.position;
        count.balls += 1;
    }

    [View, Native]
    static void Total(ref Count count)
    {
        count.total = $"{count.balls} balls, in the rooms that are loaded";
    }
}
