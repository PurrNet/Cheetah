// System queries: filters choose the entities a system or a view runs for. Written in C#.

using PurrNet;
using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Time = PurrNet.Cheetah.Builtins.Time;

[assembly: Settings(title = "System queries", tickRate = 30, maxPlayers = 1)]

// Which view's filters a body matches: the engine the game runs in colors it by this.
public enum Lane : byte { Excluded, Active, Blocked }

public struct Body : IComponent
{
    public float2 position;
    [Default(1f)] public float speed;
    [Local] public float2 seenAt; // Where a view saw it, blended between ticks
    [Local] public Lane lane;
}

public struct Moving : IComponent { }

public struct Frozen : IComponent { }

public struct Demo : ISingleton
{
    [Default(true)] public bool running;
}

// What this machine shows around the bodies.
[Local]
public struct Panel : ISingleton
{
    public float2 center; // Where its camera looks, and half the height it shows
    public float size;
    public string button; // What the engine's button says: the engine sets `pressed` when it's pressed
    public bool pressed;
}

public struct Main : IScene { }

public static class Systems
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        for (var i = 0; i < 3; i++)
        {
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, 1) }, new Moving());
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, 0) }, new Moving(), new Frozen());
            Spawn(new Body { position = new float2(i * 1.2f - 1.2f, -1) });
        }
    }

    // Only the first row matches both filters.
    [Simulate, With<Moving>, Without<Frozen>]
    static void Move(ref Body body, in Time time, in Demo demo, Entity entity)
    {
        if (!demo.running) return;
        body.position.x += body.speed * time.dt;
        if (body.position.x > 2)
        {
            body.position.x -= 4;
            entity.Snap(); // Wrap immediately instead of interpolating across the lane.
        }
    }

    // The button calls a command instead of changing match state in a view.
    [Command]
    static void SetRunning(bool value, ref Demo demo, [Sender] PlayerID sender)
    {
        demo.running = value;
    }

    [View, Native]
    static void Background(ref Panel panel)
    {
        panel.center = new float2(0);
        panel.size = 3;
    }

    [View, Native, With<Moving>, Without<Frozen>]
    static void Active(ref Body body)
    {
        body.seenAt = body.position;
        body.lane = Lane.Active;
    }

    [View, Native, With<Moving>, With<Frozen>]
    static void Blocked(ref Body body)
    {
        body.seenAt = body.position;
        body.lane = Lane.Blocked;
    }

    [View, Native, Without<Moving>]
    static void Excluded(ref Body body)
    {
        body.seenAt = body.position;
        body.lane = Lane.Excluded;
    }

    [View, Native]
    static void Labels(in Demo demo, ref Panel panel)
    {
        panel.button = demo.running ? "Pause the match" : "Resume the match";
        if (panel.pressed)
        {
            panel.pressed = false;
            PurrCommands.SetRunning(!demo.running);
        }
    }
}
