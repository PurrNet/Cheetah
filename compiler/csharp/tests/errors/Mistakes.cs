// Mistakes a Unity developer would make. A line ending in an expect comment must get that diagnostic.

using PurrNet.Cheetah;
using UnityEngine;

public struct Health : IComponent
{
    [Default(100)] public float value;
    [Default(true)] public float max; // expect: PCS0007
    float secret; // expect: PCS0004
    [Default(1f, 2f, 3f)] public Vector2 spot; // expect: PCS0006
}

public class Enemy : IComponent { } // expect: PCS0008

[Local] public struct Spark : IComponent { public int count; } // expect: PCS0037

public struct Hit : IEvent
{
    public int damage;
}

public struct Stats
{
    public float speed;
    public Stats(float speed) { this.speed = speed; if (speed < 0) this.speed = 0; } // expect: PCS0003
}

public struct Eased
{
    public float value, speed;

    // Unity's SmoothDamp with no step reads the tick's clock, which a property isn't handed
    public float Next => Mathf.SmoothDamp(value, 1f, ref speed, 0.3f); // expect: PCS0516
}

public struct Glider : IComponent
{
    public Eased eased;
    public float at;
}

[System.Flags]
public enum Sides { None = 0, Left = 1, Right = 2 }

public struct Walls : IComponent
{
    public Sides open;
    public Unity.Mathematics.bool3 blocked; // expect: PCS0300
    public Unity.Mathematics.RotationOrder order; // expect: PCS0300
}

public static class Mistakes
{
    [Simulate, With<Hit>] // expect: PCS0014
    static void Heal(ref Health health) => health.value += 1;

    [Simulate, View]
    static void Both(in Health health) { } // expect: PCS0010

    [On<Hit>]
    static void WrongEvent(Events.Spawned spawned, ref Health health) { } // expect: PCS0013

    [Simulate]
    static void TakesAStruct(ref Stats stats) { } // expect: PCS0017

    // The tick's length, as an engine's own method is handed it
    [Simulate]
    static void TakesTheDelta(ref Health health, float delta) { } // expect: PCS0017

    [Simulate]
    static void TakesUnitysTransform(ref Transform transform) { } // expect: PCS0017

    [Simulate]
    static void ChangesItsCopy(Health health)
    {
        health.value = 0; // expect: PCS0015
    }

    [Simulate]
    static void ReadsIn(in Health health)
    {
        var stats = new Stats(health.value); // expect: PCS0109
    }

    [Simulate]
    static void UsesDotNet(in Health health)
    {
        System.Console.WriteLine(health.value); // expect: PCS0200
    }

    [Simulate]
    static void Disposes(in Health health)
    {
        using (new System.IO.MemoryStream()) { } // expect: PCS0113
    }

    [Simulate]
    static void KeepsAFunc(ref Health health)
    {
        System.Func<float, float> half = System.MathF.Abs; // expect: PCS0583
        health.value = half(health.value);
    }

    // A [Flags] enum of the game's is worked on as it is written (Flags.cs has what is refused of one)
    [Simulate]
    static void WorksOnFlags(ref Walls walls)
    {
        if ((walls.open & Sides.Left) != 0) walls.open = Sides.None;
        if (walls.open.HasFlag(Sides.Right)) walls.open = Sides.None;
        walls.open |= Sides.Right;
        walls.open &= ~Sides.Left;
        walls.open = Sides.Left ^ Sides.Right;
        walls.open = ~walls.open;
    }

    [Simulate]
    static void Glides(ref Glider glider) => glider.at = glider.eased.Next;

    [Command]
    static void Quiet(int level) { } // expect: PCS0036

    [With<Health>]
    static float Helper(float x) => x; // expect: PCS0009
}

public class Behaviour
{
    [Simulate]
    void NotStatic(ref Health health) { } // expect: PCS0011
}
