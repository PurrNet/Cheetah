// Local state: a trail of sparks that is this machine's own, with no match at all. Written in C#.

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using Math = PurrNet.Cheetah.Math;
using Random = PurrNet.Cheetah.Builtins.Random;

[assembly: Settings(title = "Local state")]

[Local]
public struct Main : IScene { } // No match at all: everything here is this machine's own

public struct Spark : IComponent
{
    public float2 position;
    public float2 velocity;
    public float age;
    public float radius; // How it looks as it fades: the engine the game runs in draws it from these
    public Color color;
}

[Local]
public struct Trail : ISingleton
{
    public Random random; // This machine's own numbers, for effects
    public float2 last;
    [Default(0.9f)] public float life; // The seconds a spark lasts, which the engine's slider sets
    public int sparks;
    public string caption;
}

public static class LocalState
{
    // Views change local state: this one spawns local entities.
    [View, Native]
    static void Emit(in Devices devices, ref Trail trail)
    {
        var at = devices.pointer.position; // Devices count from the bottom left
        if (Math.Distance(at, trail.last) > 6)
        {
            var push = (at - trail.last) * 2 + trail.random.NextFloat2Direction() * 40;
            Local.Spawn(new Spark { position = at, velocity = push });
            trail.last = at;
        }
        trail.sparks = 0;
    }

    // Once for each local entity, every frame: `entity` is a LocalEntity.
    [View, Native]
    static void Sparks([Local] ref Spark spark, ref Trail trail, LocalEntity entity)
    {
        var dt = Math.Min(Frame.dt, 0.05f); // A frame's length, never a tick's
        spark.age += dt;
        if (spark.age >= trail.life)
        {
            entity.Destroy();
            return;
        }
        spark.velocity.y -= 260 * dt;
        spark.position += spark.velocity * dt;
        var left = 1 - spark.age / trail.life;
        spark.radius = 2 + 6 * left;
        spark.color = new Color(1, 0.55f + 0.4f * left, 0.25f, left);
        trail.sparks += 1;
    }

    // After every spark was counted: the line the engine shows, and the slider's value kept in its range.
    [View, Native]
    static void Hud(ref Trail trail)
    {
        trail.caption = $"{trail.sparks} local entities";
        trail.life = Math.Clamp(trail.life, 0.2f, 2);
    }
}
