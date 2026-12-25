using PurrNet.Cheetah;

// System.Math's exact functions: C#'s bits, each kept in a thousandth
public class Sums : SimulatedIdentity
{
    public int ticks;
    public double precise = 0.1;
    public float single;
    public double root, rootOfInt, floored, raised, cut, near, far, least, held;
    public float most, sharp;
    public int whole, sign, signOf, clamped, rounded, half, other;
    public long large;

    [Simulate]
    void Tick()
    {
        ticks++;
        precise = System.Math.Sqrt(precise + 1.0);
        single = ticks * 0.37f - 5f;
        root = System.Math.Sqrt(single * single);
        rootOfInt = System.Math.Sqrt(ticks) * 1000.0;
        floored = System.Math.Floor(single) + System.Math.Floor(1.2);
        raised = System.Math.Ceiling(single);
        cut = System.Math.Truncate(single);
        near = System.Math.Abs(single) + System.Math.Abs(-0.1);
        far = System.Math.Max(single, precise);
        least = System.Math.Min(0.1, precise) * 3.0;
        held = System.Math.Clamp(precise * ticks, 2.0, 30.5);
        most = System.Math.Max(single, 1.5f);
        sharp = System.MathF.Sqrt(ticks) + System.MathF.Floor(single) + System.MathF.Abs(single);
        whole = System.Math.Abs(ticks - 20) + System.Math.Max(ticks, 7) - System.Math.Min(3, ticks);
        sign = System.Math.Sign(single) * 10 + System.Math.Sign(ticks - 5);
        signOf = System.Math.Sign(0.0);
        clamped = System.Math.Clamp(ticks, 4, 9);
        rounded = (int)System.Math.Round(ticks * 0.5);
        half = (int)System.Math.Round(ticks * 0.5f);
        large = System.Math.Max(large, ticks * 3000000000L);
        other = (int)(System.Math.PI * 1000000.0);
    }
}
