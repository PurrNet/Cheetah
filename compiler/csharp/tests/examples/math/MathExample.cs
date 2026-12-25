// Purr's math, as curves a view samples into local state, written in C# the way a Unity developer would.

using System.Collections.Generic;
using PurrNet.Cheetah;
using Unity.Mathematics;
using Math = PurrNet.Cheetah.Math;

[assembly: Settings(title = "Math")]

[Local]
public struct Main : IScene { }

[Local]
public struct Plot : ISingleton
{
    [Default(1)] public int curve; // 0 to 5: the engine the game runs in sets it, from buttons of its own
    public float x; // Goes from 0 to 1, again and again

    // What the engine shows: the curve from (0, 0) to (1, 1), where x is on it, and how it's written.
    public List<float2> line;
    public float y;
    public string formula;
}

public static class Graphs
{
    // Each takes a number from 0 to 1 and gives one back.
    static float Curve(int curve, float x)
    {
        switch (curve)
        {
            case 0: return Math.Lerp(0, 1, x);
            case 1: return Math.SmoothStep(0, 1, x);
            case 2: return Math.Pow(x, 3);
            case 3: return Math.Sin(x * Math.PI);
            case 4: return Math.Frac(x * 3);
        }
        return Math.Abs(Math.Cos(x * Math.TAU * 1.5f)) * (1 - x);
    }

    static string Formula(int curve)
    {
        switch (curve)
        {
            case 0: return "Math.Lerp(0, 1, x)";
            case 1: return "Math.SmoothStep(0, 1, x)";
            case 2: return "Math.Pow(x, 3)";
            case 3: return "Math.Sin(x * Math.PI)";
            case 4: return "Math.Frac(x * 3)";
        }
        return "Math.Abs(Math.Cos(x * Math.TAU * 1.5)) * (1 - x)";
    }

    [View, Native]
    static void Graph(ref Plot plot)
    {
        plot.curve = Math.Clamp(plot.curve, 0, 5);
        plot.x += Math.Min(Frame.dt, 0.05f) * 0.4f;
        if (plot.x > 1) plot.x -= 1;

        plot.line.Clear();
        for (var i = 0; i <= 96; i++)
        {
            float at = i / 96f;
            plot.line.Add(new float2(at, Curve(plot.curve, at)));
        }
        // The same number moves the point along the curve.
        plot.y = Curve(plot.curve, plot.x);
        plot.formula = Formula(plot.curve);
    }
}
