using System.Collections.Generic;
using System.Linq;

// Plain C# the simulation runs: `Counted` only through `Heavy`, `Loaded` only from a property's code.
public static class Helpers
{
    public static int Heavy(List<int> weights) => Counted(weights) + 1;

    static int Counted(List<int> weights) => weights.Count(IsHeavy);

    static bool IsHeavy(int weight) => weight > Limit();

    static int Limit() => 4;

    public static int Loaded(List<int> weights, int least)
    {
        return weights.Where(IsHeavy).Sum(Doubled) + least;
    }

    static int Doubled(int weight) => weight * 2;
}
