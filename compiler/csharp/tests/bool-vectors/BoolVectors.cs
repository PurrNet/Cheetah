// Unity.Mathematics' vectors of bools: what a comparison of two vectors gives there (`a < b` is a bool3), and what
// math.any, math.all and math.select take. Purr has none, and each form is written as what Purr has:
// its own compare of two vectors, a function that compares part by
// part, or a vector of 1s and 0s. compiler/tests/e2e/bool_vectors_run_test.c runs what this lowers to and holds every
// answer to the one C gives part by part, a NaN and a negative zero among the values.

using PurrNet.Cheetah;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Bool vectors", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Probe : IComponent
{
    public float3 a, b, lo, hi;
    public int3 i, j;
    public double2 wide, wider;
    public float4 four;
    public bool flag;
    public int steps;

    public bool allEqual, anyDiffers, same, intsEqual;
    public bool anyEqual, allDiffer, allLess, anyLess, allLessOrEqual, anyGreater, allGreaterOrEqual, intsLess, doubles, fours, number;
    public bool inside, outside, notAll, notAny, both, nonzero, everyNonzero, worked;
    public bool kept, flipped, part, made, compared, joined, chosen, oneOrOther, passed;
    public float3 picked, pickedByParts, pickedOrZero, pickedWorked;
    public int3 pickedInts;
    public float one;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Probe());

    // Every part equal and any part different are Purr's own compare of two vectors
    [Simulate]
    static void Whole(ref Probe p)
    {
        p.allEqual = math.all(p.a == p.b);
        p.anyDiffers = math.any(p.a != p.b);
        p.same = p.a.Equals(p.b);
        p.intsEqual = math.all(p.i == p.j);
    }

    // Any other comparison is made part by part, by a function written once for the comparison and the type
    [Simulate]
    static void Parts(ref Probe p)
    {
        p.anyEqual = math.any(p.a == p.b);
        p.allDiffer = math.all(p.a != p.b);
        p.allLess = math.all(p.a < p.b);
        p.anyLess = math.any(p.a < p.b);
        p.allLessOrEqual = math.all(p.a <= p.b);
        p.anyGreater = math.any(p.a > p.b);
        p.allGreaterOrEqual = math.all(p.a >= p.b);
        p.intsLess = math.any(p.i < p.j);
        p.doubles = math.all(p.wide < p.wider);
        // A number beside a vector is a vector of it
        p.fours = math.any(p.four > 1f);
        p.number = math.all(p.a > 0f) && math.any(3 == p.i);
    }

    // `&` under math.all is all of each, `|` under math.any any of either, and `!` turns one into the other
    [Simulate]
    static void Joined(ref Probe p)
    {
        p.inside = math.all(p.a >= p.lo & p.a <= p.hi);
        p.outside = math.any(p.a < p.lo | p.a > p.hi);
        p.notAll = math.any(!(p.a < p.b));
        p.notAny = math.all(!(p.a < p.b));
        // Any part that is both is asked of the parts: a vector of 1s and 0s
        p.both = math.any(p.a >= p.lo & p.a <= p.hi);
        // Of a vector of numbers, whether its parts are other than zero
        p.nonzero = math.any(p.i);
        p.everyNonzero = math.all(p.a);
    }

    // A second side that does something is worked out whatever the first says, as C# does
    [Simulate]
    static void Worked(ref Probe p)
    {
        p.worked = math.all(p.a >= p.lo & Step(ref p) <= p.hi);
    }

    static float3 Step(ref Probe p)
    {
        p.steps += 1;
        return p.b;
    }

    // Kept in a local, a vector of bools is a vector of 1s and 0s
    [Simulate]
    static void Kept(ref Probe p)
    {
        bool3 less = p.a < p.b;
        var more = p.a > p.b;
        bool3 either = less | more;
        bool3 neither = !either;
        p.kept = math.all(either ^ less);
        p.flipped = math.any(neither);
        p.part = less.x || more.y;
        var made = new bool3(p.flag, less.yz);
        made.x = !made.x;
        p.made = math.any(made);
        bool3 every = p.flag;
        p.compared = math.all((less == more) | every);
        // `&=` of two, and of a part
        bool3 joined = p.a >= p.lo;
        joined &= p.a <= p.hi;
        joined.z |= p.flag;
        p.joined = math.all(joined);
        // One or the other, and one with nothing in it
        bool3 chosen = p.flag ? less : default;
        p.chosen = math.any(chosen);
        p.oneOrOther = math.all(p.flag ? less : more);
    }

    // One a method takes and gives
    [Simulate]
    static void Passed(ref Probe p) => p.passed = math.all(Below(p.a, p.hi) & Above(p.a < p.b));

    static bool3 Below(float3 value, float3 top) => value < top;

    static bool3 Above(bool3 below) => !below;

    // math.select: by a bool, one or the other; by a vector of bools, part by part
    [Simulate]
    static void Select(ref Probe p)
    {
        p.picked = math.select(p.a, p.b, p.flag);
        p.one = math.select(1f, 2f, p.flag);
        p.pickedByParts = math.select(p.a, p.b, p.a < p.b);
        p.pickedInts = math.select(p.i, p.j, p.i < p.j);
        // A number where a vector is chosen from is a vector of it
        p.pickedOrZero = math.select(0f, p.b, p.a < p.b);
        // C# works out both of what it chooses from
        p.pickedWorked = math.select(p.a, Step(ref p), p.flag);
    }
}
