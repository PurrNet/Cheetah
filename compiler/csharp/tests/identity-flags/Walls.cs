// A [Flags] enum as it is written in Unity, every form once: joined, tested, cleared, set in place, cast both ways,
// switched on, shown as text and handed to a method. compiler/tests/e2e/identity_flags_test.c runs the Purr this
// lowers to, and holds every field below, tick by tick, to what C# itself gives for this same file
// (compiler/tests/e2e/identity_flags_csharp, which compiles it as plain C# and runs it). ../flags is the same game
// in static methods.

using System.Collections.Generic;
using PurrNet.Cheetah;

public class Walls : SimulatedIdentity
{
    public const Sides Corner = Sides.Left | Sides.Top;

    public int ticks;
    public Sides open = Sides.Left | Sides.Top;
    public Traits traits = Traits.Fast;

    // Every value of Sides over sixteen ticks, and a few of Traits
    [Simulate]
    void Turns()
    {
        ticks++;
        open = (Sides)(ticks * 5 % 16);
        traits = (Traits)(1 << ticks % 3) | (ticks % 4 == 0 ? Traits.Boss : 0);
    }

    public int tests;
    public bool any;
    public Mode mode;

    // Tests: HasFlag of one member, of several and of none, the mask against zero both ways round, the mask against
    // itself and against a member, the whole value against zero, against a member and against members joined
    [Simulate]
    void Tests()
    {
        tests = 0;
        if (open.HasFlag(Sides.Left)) tests += 1;
        if (open.HasFlag(Sides.Left | Sides.Top)) tests += 2;
        if ((open & Sides.Right) != 0) tests += 4;
        if ((open & Sides.Right) == 0) tests += 8;
        if (0 != (open & Sides.Walls)) tests += 16;
        if ((open & Corner) == Corner) tests += 32;
        if ((open & Sides.Walls) == Sides.Left) tests += 64;
        if (open == 0) tests += 128;
        if (open != 0) tests += 256;
        if (open == Sides.None) tests += 512;
        if (open == (Sides.Left | Sides.Top)) tests += 1024;
        if (open.HasFlag(Sides.None)) tests += 2048;
        if (mode == 0) tests += 4096;
        if (!open.HasFlag(Sides.Bottom) && (open | Sides.Bottom).HasFlag(Sides.Bottom)) tests += 8192;
        any = traits.HasFlag(Traits.Boss) || (traits & (Traits.Fast | Traits.Flying)) != 0;
    }

    public Sides joined, both, either, rest, cleared, sets, pick, last;
    public Mood mood;
    public Team teams;
    public List<Sides> seen;
    public int seenCount;

    // The operators, their compound forms, and a value that is one side of a `?:` or goes into a list
    [Simulate]
    void Joins()
    {
        joined = open | Sides.Bottom;
        both = open & Sides.Walls;
        either = open ^ Sides.All;
        rest = ~open & Sides.All;
        cleared = open & ~Sides.Left;
        sets = open;
        sets |= Sides.Right;
        sets &= ~Sides.Left;
        sets ^= Sides.Top;
        traits |= Traits.Strong;
        mood = Mood.Hot | (ticks % 2 == 0 ? Mood.Cold : Mood.Calm);
        teams = Team.Red | Team.Blue;
        teams &= ~Team.Red;
        if (ticks % 3 == 0) teams ^= Team.Green;
        pick = any ? Sides.Left : Sides.Right | Sides.Top;
        seen.Add(open | pick);
        seenCount = seen.Count;
        last = seen[seen.Count - 1];
    }

    public int number;
    public Sides back, low, none;
    public long wide;
    public Traits narrowed;
    public Mode fromSides;
    public Team fromSome;
    public float half;

    // Numbers, both ways: a value's number as an int, a byte, a long and a float; the value a number is, from an int,
    // from a long, from another enum's value; and the zero that is no member
    [Simulate]
    void Numbers()
    {
        number = (int)open + (int)(open & Sides.Walls) * 16 + (byte)rest * 256;
        back = (Sides)(number % 16);
        low = (Sides)(number & 3);
        none = (Sides)0;
        wide = (long)traits;
        narrowed = (Traits)wide;
        mode = (Mode)(ticks % 3);
        fromSides = (Mode)open;
        fromSome = (Team)(open & (Sides.Left | Sides.Right | Sides.Top));
        half = (float)open / 2;
    }

    public int kind, texts;
    public Sides handed;
    public bool top;

    // A switch on a value with members joined in a label, text, and a value handed to a method and given back
    [Simulate]
    void Says()
    {
        switch (open)
        {
            case Sides.None:
                kind = 0;
                break;
            case Sides.Left | Sides.Top:
            case Sides.All:
                kind = 2;
                break;
            default:
                kind = 1;
                break;
        }
        texts = open.ToString().Length + $"{traits}".Length * 100;
        if (open.ToString() == "Left, Top") texts += 10000;
        if ($"{open}" == "All") texts += 20000;
        if (open.ToString() == "Walls, Top") texts += 40000;
        if (mood.ToString() == "Both") texts += 80000;
        handed = Without(open, Sides.Left);
        top = Has(Sides.Top);
    }

    static Sides Without(Sides from, Sides what) => from & ~what;

    bool Has(Sides what) => (open & what) == what;

    public int over;
    public Sides given, zero;

    // What is left of C#'s 0: a mask asked whether it is more than it, a label that is it and a method that gives
    // it; and a parameter with a value of its own
    [Simulate]
    void Zeros()
    {
        over = 0;
        if ((open & Sides.Walls) > 0) over += 1;
        switch (open & Sides.Left)
        {
            case 0:
                over += 2;
                break;
            default:
                over += 4;
                break;
        }
        given = Or(open & Sides.Walls);
        zero = Or(open, Sides.Top) == Sides.All ? NoSides() : Or(open, Sides.Right);
        if (NoSides() == 0) over += 8;
    }

    static Sides Or(Sides a, Sides b = Sides.Bottom) => a | b;

    static Sides NoSides()
    {
        return 0;
    }
}
