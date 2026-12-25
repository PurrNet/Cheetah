// A match that moves five times a second and what a view sees of it, written in C# the way a Unity developer would.

using PurrNet.Cheetah;
using Unity.Mathematics;
using Math = PurrNet.Cheetah.Math;
using Time = PurrNet.Cheetah.Builtins.Time;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Tick rate", tickRate = 5, maxPlayers = 1)] // Five ticks a second

public struct Mover : IComponent
{
    public float angle;
    public float2 position;       // A view sees it blended between the last two ticks
    [Snap] public float2 stepped; // Kept out of blending: as the last tick left it
}

public struct Main : IScene { }

// What this machine shows of the match: the engine the game runs in reads it every frame.
[Local]
public struct Markers : ISingleton
{
    public float2 blended; // Moves smoothly around the circle
    public float2 stepped; // Jumps five times a second
    public string caption;
}

public static class TickRate
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) =>
        Spawn(new Mover { position = new float2(1.3f, 0), stepped = new float2(1.3f, 0) });

    // The match only moves five times a second.
    [Simulate]
    static void Orbit(ref Mover mover, in Time time)
    {
        mover.angle += time.dt * 1.6f;
        mover.position = new float2(Math.Cos(mover.angle), Math.Sin(mover.angle)) * 1.3f;
        mover.stepped = mover.position;
    }

    // Views run every frame, and read the same match.
    [View, Native]
    static void Show(in Mover mover, in Time time, ref Markers markers)
    {
        markers.blended = mover.position;
        markers.stepped = mover.stepped;
        markers.caption = $"tick {time.tick}, at {time.tickRate} ticks a second";
    }
}
