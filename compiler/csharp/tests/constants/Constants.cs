// Constants: a float or a double written in C# is the same number in Purr, however small, large or long. Each of
// these was another number, or stopped the lowering, while a number that .NET writes with an exponent went through
// a decimal: 1e-30f and float.Epsilon were 0, 0.000012345678f and 123456789012f kept seven digits of their nine,
// and float.MaxValue and 1e30f threw.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Consts : IComponent
{
    [Default(int.MinValue)] public int minimum;
    public float tiny;
    public float least;
    public float most;
    public float lowest;
    public float digits;
    public float big;
    public float huge;
    public float plain;
    public float whole;
    public float guarded;
    public double fine;
    public double far;
    public double exact;
}

public struct Main : IScene { }

public static class Numbers
{
    const float Least = float.Epsilon;
    const float Reach = 1e30f;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Consts());

    [Simulate]
    static void Write(ref Consts c)
    {
        c.tiny = 1e-30f;
        c.least = float.Epsilon;
        c.most = float.MaxValue;
        c.lowest = float.MinValue;
        c.digits = 0.000012345678f;
        c.big = 123456789012f;
        c.huge = Reach;
        c.plain = 0.1f;
        c.whole = 100000f;
        c.guarded = c.plain / (c.whole + Least);
        c.fine = 1e-300;
        c.far = 1.7976931348623157e308;
        c.exact = 0.1234567890123456789;
    }
}
