// The twin of ../forms-run in static methods, whose schedule must be this one's: the same fields in a component,
// and each method's lines on the component it is handed. ../statements has what static methods write besides.

using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Forms", tickRate = 30, maxPlayers = 2)]

public enum Shape { Dot, Line, Square }

public struct Step
{
    public int size;
    public Shape shape;
}

public struct Main : IScene { }

public struct Forms : IComponent
{
    public int ticks;
    public int loops, skipped, spread;
    public int picked, sized, shapeScore;
    public int least, most, first, second, nested;
    public (int low, int high) range;
    public List<(int id, int weight)> pairs;
    public int listed;
    public int counted, factorial;
    public int stepped, laneSum;
    public int lowest, texts;
    public int chained, chainedToo, halved, kept, hopped;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Forms());
    }

    [Simulate]
    static void Count(ref Forms forms)
    {
        forms.ticks++;
    }

    [Simulate]
    static void Loops(ref Forms forms)
    {
        forms.loops = 0;
        forms.skipped = 0;
        int i = 0;
        do
        {
            i++;
            forms.loops += i;
        } while (i < forms.ticks % 4);
        int j = 0;
        do
        {
            j++;
            if (j % 3 == 0)
            {
                forms.skipped++;
                continue;
            }
            forms.loops++;
        } while (j < forms.ticks);
        int low = forms.ticks, high = forms.ticks * 2, unused;
        unused = low;
        forms.spread = 0;
        for (int lo = 0, hi = forms.ticks; lo < hi; lo++, hi--)
            forms.spread += hi - lo;
        forms.spread += high - low;
    }

    [Simulate]
    static void Switches(ref Forms forms)
    {
        string name = (forms.ticks % 3) switch { 0 => "zero", 1 => "one", _ => "many" };
        switch (name)
        {
            case "zero":
                forms.picked = 10;
                break;
            case "one":
            case "uno":
                forms.picked = 20;
                break;
            default:
                forms.picked = 30;
                break;
        }
        switch (forms.ticks)
        {
            case < 3:
                forms.sized = 1;
                break;
            case >= 3 and < 8 when forms.ticks % 2 == 0:
                forms.sized = 2;
                break;
            case 9 or 11:
                forms.sized = 3;
                break;
            default:
                forms.sized = 4;
                break;
        }
        var step = new Step { size = forms.ticks % 5, shape = (Shape)(forms.ticks % 3) };
        forms.shapeScore = step switch
        {
            { size: 0 } => 0,
            { shape: Shape.Square, size: > 2 } => 5,
            { shape: Shape.Line or Shape.Square } => 3,
            _ => 1,
        };
        if (step is { size: > 1, shape: not Shape.Dot })
            forms.shapeScore += 100;
        forms.shapeScore += (forms.ticks % 2, step.size) switch
        {
            (0, 0) => 1000,
            (0, _) => 2000,
            (_, > 3) => 3000,
            _ => 0,
        };
    }

    static (int low, int high) Bounds(int n) => (n / 2, n * 2);

    [Simulate]
    static void Tuples(ref Forms forms)
    {
        var (lo, hi) = Bounds(forms.ticks);
        forms.least = lo;
        forms.most = hi;
        if (forms.ticks == 1)
            (forms.first, forms.second) = (1, 2);
        (forms.first, forms.second) = (forms.second, forms.first + forms.second);
        forms.range = (lo, hi);
        forms.nested = forms.range == (0, 2) ? -1 : forms.range.low + forms.range.high;
        ((int x, int y), int z) = ((forms.ticks, 1), 2);
        forms.nested += x * 100 + y * 10 + z;
    }

    [Simulate]
    static void Pairs(ref Forms forms)
    {
        if (forms.pairs.Count < 4)
            forms.pairs.Add((forms.ticks, forms.ticks * 3));
        forms.listed = 0;
        foreach (var (id, weight) in forms.pairs)
            forms.listed += id * weight;
    }

    [Simulate]
    static void Functions(ref Forms forms)
    {
        int seen = 0;
        void Add(int by) { seen += by; }
        Add(forms.ticks);
        Add(2);
        int Fact(int k) => k <= 1 ? 1 : k * Fact(k - 1);
        forms.counted = seen + Twice(forms.ticks);
        forms.factorial = Fact(forms.ticks % 6);
        int Twice(int v) => Sum(v, v);
        static int Sum(int p, int q) => p + q;
    }

    [Simulate]
    static void Refs(ref Forms forms)
    {
        var step = new Step { size = forms.ticks };
        ref int size = ref step.size;
        size *= 3;
        forms.stepped = step.size;
        var lanes = new int[4];
        for (int k = 0; k < 4; k++)
        {
            ref int lane = ref lanes[k];
            lane += k + forms.ticks;
        }
        int at = forms.ticks % 4;
        ref int one = ref lanes[at];
        at = 0;
        one = -one;
        forms.laneSum = lanes[0] + lanes[1] * 10 + lanes[2] * 100 + lanes[3] * 1000 + at;
    }

    [Simulate]
    static void Texts(ref Forms forms)
    {
        forms.lowest = int.MinValue + forms.ticks;
        string tabbed = $"a\t{forms.ticks}\r\n";
        string quoted = "it\'s \u00e9";
        string path = $@"C:\games\{forms.ticks}";
        forms.texts = tabbed.Length + quoted.Length * 100 + path.Length * 10000;
    }

    [Simulate]
    static void Chained(ref Forms forms)
    {
        int a, b;
        a = b = forms.ticks;
        forms.chained = forms.chainedToo = a + b;
        forms.halved = forms.chained += b = a / 2;
        int c = a = forms.ticks % 5;
        if (c > 2) forms.chainedToo = a = b;
        else a = b = c;
        for (a = b = 0; a < 3; a = b = a + 1) forms.chained += b;
        var lanes = new int[2];
        lanes[0] = lanes[1] = a + c;
        forms.halved += lanes[0] * 100 + lanes[1];
    }

    [Simulate]
    static void Stepped(ref Forms forms)
    {
        var left = new List<int>();
        for (int i = 0; i < forms.ticks; i++) left.Add(i);
        for (int i = 0; i < left.Count; i++)
        {
            if (left[i] % 3 != 0) continue;
            left.RemoveAt(i);
            i--;
        }
        forms.kept = left.Count;
        for (int i = 0; i < left.Count; i++) forms.kept = forms.kept * 7 % 10007 + left[i];
        forms.hopped = 0;
        for (int i = 0; i < forms.ticks; i++)
        {
            forms.hopped = forms.hopped * 3 % 10007 + i;
            if (i % 4 == 1) i += 2;
            else Hop(ref i);
        }
    }

    static void Hop(ref int at)
    {
        if (at % 5 == 0) at++;
    }
}
