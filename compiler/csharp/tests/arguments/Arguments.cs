// What calls and filters are given: a field by `ref`, a list written where it's passed, the members of the engine's
// enums, a Rect, degrees written as radians and a color made of its parts; a view that takes nothing, and a filter on
// a component of this machine's entities.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Animation = PurrNet.Cheetah.Builtins.Animation;
using Time = PurrNet.Cheetah.Builtins.Time;
using Pose = PurrNet.Cheetah.Builtins.Pose;

public struct Mover : IComponent
{
    public Vector2 position;
    public float heading;
    public int bumps;
    public Color tint;
    public Pose pose;
    public Animation clip;
    public List<int> path;
}

public struct Flash : IComponent
{
    [Default(2)] public int frames;
}

public struct Marked : IComponent { }

public struct Main : IScene { }

public static class Arguments
{
    [On<Events.EarlySpawned>, With(typeof(Main))]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Mover());

    [Simulate]
    static void Turn(ref Mover mover, in Time time)
    {
        Bump(ref mover.bumps, 2);
        mover.heading += math.radians(90f) * time.dt;
        mover.tint = Colors.Of(new float3(1, 0.5f, 0), 0.5f);
        mover.pose.Sample(mover.clip, time.dt, Playback.Loop);
        if (Total(new List<int> { 1, 2, mover.bumps }) > 9 && Holds(Playback.Clamp)) mover.path.Add(mover.bumps);
        var area = new Rect(0, 0, 8, 4);
        if (!area.Contains(mover.position)) mover.position = area.center;
    }

    [View, Native]
    static void Blink()
    {
        Local.Spawn(new Flash(), new Marked());
    }

    [View, Native, With(typeof(Marked), Local = true)]
    static void Fade([Local] ref Flash flash, LocalEntity entity)
    {
        flash.frames -= 1;
        if (flash.frames <= 0) entity.Destroy();
    }

    static void Bump(ref int count, int by) => count += by;

    static int Total(List<int> values)
    {
        var total = 0;
        foreach (var value in values) total += value;
        return total;
    }

    static bool Holds(Playback playback) => playback == Playback.Clamp;
}
