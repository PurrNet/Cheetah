using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Scores : ISingleton
{
    public long @class;
    public long @int;
}

public static class Logic
{
    [Simulate]
    static void Step(ref Scores scores)
    {
        scores.@class += 0b_1010 + 1__000 + 0x_FF;
        scores.@int += scores.@class + 0B1111L + 1_000;
    }
}
