// A generator as a value: the same seed rolls the same numbers. Written in C#.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using Math = PurrNet.Cheetah.Math;
using Random = PurrNet.Cheetah.Builtins.Random;

[assembly: Settings(title = "Random")]

[Local]
public struct Main : IScene { }

// A dot as the seed rolled it.
public struct Dot
{
    public float2 at;
    public float size;
    public Color color;
}

[Local]
public struct Dice : ISingleton
{
    [Default(7)] public int seed;   // The engine the game runs in sets these two, from sliders of its own
    [Default(400)] public int dots;
    public List<Dot> scattered;     // What it shows: the dots, and the first rolls as text
    public string rolls;
}

public static class RandomExample
{
    [View, Native]
    static void Scatter(ref Dice dice)
    {
        dice.seed = Math.Clamp(dice.seed, 0, 20);
        dice.dots = Math.Clamp(dice.dots, 10, 2000);

        // A generator is a value. The same seed rolls the same numbers, on every
        // machine and in every frame: the dots stay where they are.
        var random = new Random(dice.seed);
        dice.scattered.Clear();
        for (var i = 0; i < dice.dots; i++)
        {
            var at = random.NextFloat2Direction() * Math.Sqrt(random.NextFloat()) * 1.5f;
            var size = random.NextFloat(0.015f, 0.05f);
            var color = new Color(1, random.NextFloat(0.5f, 0.85f), random.NextFloat(0.1f, 0.45f));
            dice.scattered.Add(new Dot { at = at, size = size, color = color });
        }

        // Another generator with that seed starts the same sequence over.
        var die = new Random(dice.seed);
        var rolls = $"Random({dice.seed}) rolls";
        for (var i = 0; i < 8; i++) rolls += $" {die.NextInt(1, 7)}";
        dice.rolls = rolls;
    }
}
