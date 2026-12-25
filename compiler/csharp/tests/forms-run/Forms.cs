// C#'s own statements and forms, as a simulated class writes them: `do ... while`, several locals in one
// declaration, a `for` with two variables and two steps, `switch` with patterns and `when`, `switch` expressions,
// `is` with patterns, tuples, deconstruction and swaps, `foreach` that takes its element apart, local functions and
// `ref` locals, the lowest int, C#'s text escapes and chained assignments. Each answer changes from tick to tick, and compiler/tests/e2e/forms_run_test.c holds every public
// field below, tick by tick, to what C# itself gives for this same file (forms-run.csharp.expected, which purr-cs
// writes by running it as plain C#). ../forms is the same in static methods.

using System.Collections.Generic;
using PurrNet.Cheetah;

public enum Shape { Dot, Line, Square }

public struct Step
{
    public int size;
    public Shape shape;
}

public class Forms : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count()
    {
        ticks++;
    }

    public int loops, skipped, spread;

    // `do ... while` runs its body once before the test, also when the test is false from the start; a `continue`
    // in it goes to the test. Several locals declared at once, and a `for` that walks two of them towards each other
    [Simulate]
    void Loops()
    {
        loops = 0;
        skipped = 0;
        int i = 0;
        do
        {
            i++;
            loops += i;
        } while (i < ticks % 4);
        int j = 0;
        do
        {
            j++;
            if (j % 3 == 0)
            {
                skipped++;
                continue;
            }
            loops++;
        } while (j < ticks);
        int low = ticks, high = ticks * 2, unused;
        unused = low;
        spread = 0;
        for (int lo = 0, hi = ticks; lo < hi; lo++, hi--)
            spread += hi - lo;
        spread += high - low;
    }

    public int picked, sized, shapeScore;

    // `switch` on text, with patterns and `when`; `switch` expressions on a number, on a struct's fields and on a
    // tuple; `is` with a property pattern
    [Simulate]
    void Switches()
    {
        string name = (ticks % 3) switch { 0 => "zero", 1 => "one", _ => "many" };
        switch (name)
        {
            case "zero":
                picked = 10;
                break;
            case "one":
            case "uno":
                picked = 20;
                break;
            default:
                picked = 30;
                break;
        }
        switch (ticks)
        {
            case < 3:
                sized = 1;
                break;
            case >= 3 and < 8 when ticks % 2 == 0:
                sized = 2;
                break;
            case 9 or 11:
                sized = 3;
                break;
            default:
                sized = 4;
                break;
        }
        var step = new Step { size = ticks % 5, shape = (Shape)(ticks % 3) };
        shapeScore = step switch
        {
            { size: 0 } => 0,
            { shape: Shape.Square, size: > 2 } => 5,
            { shape: Shape.Line or Shape.Square } => 3,
            _ => 1,
        };
        if (step is { size: > 1, shape: not Shape.Dot })
            shapeScore += 100;
        shapeScore += (ticks % 2, step.size) switch
        {
            (0, 0) => 1000,
            (0, _) => 2000,
            (_, > 3) => 3000,
            _ => 0,
        };
    }

    public int least, most, first, second, nested;
    (int low, int high) range;

    static (int low, int high) Bounds(int n) => (n / 2, n * 2);

    // A tuple returned and taken apart, kept in a field and compared; two fields swapped; a nested deconstruction
    [Simulate]
    void Tuples()
    {
        var (lo, hi) = Bounds(ticks);
        least = lo;
        most = hi;
        if (ticks == 1)
            (first, second) = (1, 2);
        (first, second) = (second, first + second);
        range = (lo, hi);
        nested = range == (0, 2) ? -1 : range.low + range.high;
        ((int x, int y), int z) = ((ticks, 1), 2);
        nested += x * 100 + y * 10 + z;
    }

    public List<(int id, int weight)> pairs;
    public int listed;

    // `foreach` that takes each element apart
    [Simulate]
    void Pairs()
    {
        if (pairs.Count < 4)
            pairs.Add((ticks, ticks * 3));
        listed = 0;
        foreach (var (id, weight) in pairs)
            listed += id * weight;
    }

    public int counted, factorial;

    // Local functions: one that changes a local of its method, one that calls itself, one used before it is
    // declared and one that is `static`
    [Simulate]
    void Functions()
    {
        int seen = 0;
        void Add(int by) { seen += by; }
        Add(ticks);
        Add(2);
        int Fact(int k) => k <= 1 ? 1 : k * Fact(k - 1);
        counted = seen + Twice(ticks);
        factorial = Fact(ticks % 6);
        int Twice(int v) => Sum(v, v);
        static int Sum(int p, int q) => p + q;
    }

    public int stepped, laneSum;

    // `ref` locals: a local struct's field, and an element of a local array whose index changes after it is named
    [Simulate]
    void Refs()
    {
        var step = new Step { size = ticks };
        ref int size = ref step.size;
        size *= 3;
        stepped = step.size;
        var lanes = new int[4];
        for (int k = 0; k < 4; k++)
        {
            ref int lane = ref lanes[k];
            lane += k + ticks;
        }
        int at = ticks % 4;
        ref int one = ref lanes[at];
        at = 0;
        one = -one;
        laneSum = lanes[0] + lanes[1] * 10 + lanes[2] * 100 + lanes[3] * 1000 + at;
    }

    public int lowest, texts;

    // The lowest int, and text with a tab, a carriage return, escapes the simulation writes another way (`\'`,
    // `\u00e9`) and a verbatim interpolated path: what C# makes of each, counted
    [Simulate]
    void Texts()
    {
        lowest = int.MinValue + ticks;
        string tabbed = $"a\t{ticks}\r\n";
        string quoted = "it\'s \u00e9";
        string path = $@"C:\games\{ticks}";
        texts = tabbed.Length + quoted.Length * 100 + path.Length * 10000;
    }

    public int chained, chainedToo, halved;

    // `a = b = v;`: each place is given the value, the last first, in a line, a declaration, an `if` and a `for`
    [Simulate]
    void Chained()
    {
        int a, b;
        a = b = ticks;
        chained = chainedToo = a + b;
        halved = chained += b = a / 2;
        int c = a = ticks % 5;
        if (c > 2) chainedToo = a = b;
        else a = b = c;
        for (a = b = 0; a < 3; a = b = a + 1) chained += b;
        var lanes = new int[2];
        lanes[0] = lanes[1] = a + c;
        halved += lanes[0] * 100 + lanes[1];
    }

    public int kept, hopped;

    // A `for` whose body changes its number: an element taken out and the next one gone to, a number skipped, and a
    // number a method is given to change
    [Simulate]
    void Stepped()
    {
        var left = new List<int>();
        for (int i = 0; i < ticks; i++) left.Add(i);
        for (int i = 0; i < left.Count; i++)
        {
            if (left[i] % 3 != 0) continue;
            left.RemoveAt(i);
            i--;
        }
        kept = left.Count;
        for (int i = 0; i < left.Count; i++) kept = kept * 7 % 10007 + left[i];
        hopped = 0;
        for (int i = 0; i < ticks; i++)
        {
            hopped = hopped * 3 % 10007 + i;
            if (i % 4 == 1) i += 2;
            else Hop(ref i);
        }
    }

    static void Hop(ref int at)
    {
        if (at % 5 == 0) at++;
    }
}
