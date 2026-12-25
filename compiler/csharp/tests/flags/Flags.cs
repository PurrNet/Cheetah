// The twin of ../identity-flags in static methods, whose schedule must be this one's: the same enums, the same
// fields in two components, and each method's lines on the component it is handed.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Flags", tickRate = 30, maxPlayers = 2)]

[Flags]
public enum Sides : byte
{
    None = 0,
    Left = 1,
    Right = 2,
    Top = 4,
    Bottom = 8,
    Walls = Left | Right,
    All = Left | Right | Top | Bottom,
}

[Flags]
public enum Traits
{
    Fast = 1 << 0,
    Strong = 1 << 1,
    Flying = 1 << 2,
    Boss = 1 << 30,
}

[Flags]
public enum Mood : ushort { Calm, Hot, Cold, Both } // expect: PCS0914

public enum Team { Red = 1, Blue = 2, Green = 4 } // expect: PCS0913

public enum Mode { Idle, Open, Shut, Past = Shut + 1 }

public struct Main : IScene { }

public struct Strays : IComponent
{
    [Default(Sides.Left)] public Sides held;
    [Default(17)] public int seventeen;
    public int others, kept, text, every;
}

public struct Walls : IComponent
{
    public int ticks;
    [Default(Sides.Left | Sides.Top)] public Sides open;
    [Default(Traits.Fast)] public Traits traits;
    public int tests;
    public bool any;
    public Mode mode;
    public Sides joined, both, either, rest, cleared, sets, pick, last;
    public Mood mood;
    public Team teams;
    public List<Sides> seen;
    public int seenCount;
    public int number;
    public Sides back, low, none;
    public long wide;
    public Traits narrowed;
    public Mode fromSides;
    public Team fromSome;
    public float half;
    public int kind, texts;
    public Sides handed;
    public bool top;
    public int over;
    public Sides given, zero;
}

public static class Flags
{
    public const Sides Corner = Sides.Left | Sides.Top;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Walls());
        Spawn(new Strays());
    }

    [Simulate]
    static void Differ(ref Strays strays)
    {
        strays.every = (int)(Traits)(-1);
        strays.others = (int)~strays.held;
        strays.kept = (int)(Sides)strays.seventeen;
        strays.text = (Team.Red | Team.Blue).ToString().Length;
    }

    [Simulate]
    static void Turns(ref Walls walls)
    {
        walls.ticks++;
        walls.open = (Sides)(walls.ticks * 5 % 16);
        walls.traits = (Traits)(1 << walls.ticks % 3) | (walls.ticks % 4 == 0 ? Traits.Boss : 0);
    }

    [Simulate]
    static void Tests(ref Walls walls)
    {
        walls.tests = 0;
        if (walls.open.HasFlag(Sides.Left)) walls.tests += 1;
        if (walls.open.HasFlag(Sides.Left | Sides.Top)) walls.tests += 2;
        if ((walls.open & Sides.Right) != 0) walls.tests += 4;
        if ((walls.open & Sides.Right) == 0) walls.tests += 8;
        if (0 != (walls.open & Sides.Walls)) walls.tests += 16;
        if ((walls.open & Corner) == Corner) walls.tests += 32;
        if ((walls.open & Sides.Walls) == Sides.Left) walls.tests += 64;
        if (walls.open == 0) walls.tests += 128;
        if (walls.open != 0) walls.tests += 256;
        if (walls.open == Sides.None) walls.tests += 512;
        if (walls.open == (Sides.Left | Sides.Top)) walls.tests += 1024;
        if (walls.open.HasFlag(Sides.None)) walls.tests += 2048;
        if (walls.mode == 0) walls.tests += 4096;
        if (!walls.open.HasFlag(Sides.Bottom) && (walls.open | Sides.Bottom).HasFlag(Sides.Bottom)) walls.tests += 8192;
        walls.any = walls.traits.HasFlag(Traits.Boss) || (walls.traits & (Traits.Fast | Traits.Flying)) != 0;
    }

    [Simulate]
    static void Joins(ref Walls walls)
    {
        walls.joined = walls.open | Sides.Bottom;
        walls.both = walls.open & Sides.Walls;
        walls.either = walls.open ^ Sides.All;
        walls.rest = ~walls.open & Sides.All;
        walls.cleared = walls.open & ~Sides.Left;
        walls.sets = walls.open;
        walls.sets |= Sides.Right;
        walls.sets &= ~Sides.Left;
        walls.sets ^= Sides.Top;
        walls.traits |= Traits.Strong;
        walls.mood = Mood.Hot | (walls.ticks % 2 == 0 ? Mood.Cold : Mood.Calm);
        walls.teams = Team.Red | Team.Blue;
        walls.teams &= ~Team.Red;
        if (walls.ticks % 3 == 0) walls.teams ^= Team.Green;
        walls.pick = walls.any ? Sides.Left : Sides.Right | Sides.Top;
        walls.seen.Add(walls.open | walls.pick);
        walls.seenCount = walls.seen.Count;
        walls.last = walls.seen[walls.seen.Count - 1];
    }

    [Simulate]
    static void Numbers(ref Walls walls)
    {
        walls.number = (int)walls.open + (int)(walls.open & Sides.Walls) * 16 + (byte)walls.rest * 256;
        walls.back = (Sides)(walls.number % 16);
        walls.low = (Sides)(walls.number & 3);
        walls.none = (Sides)0;
        walls.wide = (long)walls.traits;
        walls.narrowed = (Traits)walls.wide;
        walls.mode = (Mode)(walls.ticks % 3);
        walls.fromSides = (Mode)walls.open;
        walls.fromSome = (Team)(walls.open & (Sides.Left | Sides.Right | Sides.Top));
        walls.half = (float)walls.open / 2;
    }

    [Simulate]
    static void Says(ref Walls walls)
    {
        switch (walls.open)
        {
            case Sides.None:
                walls.kind = 0;
                break;
            case Sides.Left | Sides.Top:
            case Sides.All:
                walls.kind = 2;
                break;
            default:
                walls.kind = 1;
                break;
        }
        walls.texts = walls.open.ToString().Length + $"{walls.traits}".Length * 100;
        if (walls.open.ToString() == "Left, Top") walls.texts += 10000;
        if ($"{walls.open}" == "All") walls.texts += 20000;
        if (walls.open.ToString() == "Walls, Top") walls.texts += 40000;
        if (walls.mood.ToString() == "Both") walls.texts += 80000;
        walls.handed = Without(walls.open, Sides.Left);
        walls.top = Has(walls, Sides.Top);
    }

    static Sides Without(Sides from, Sides what) => from & ~what;

    static bool Has(in Walls walls, Sides what) => (walls.open & what) == what;

    [Simulate]
    static void Zeros(ref Walls walls)
    {
        walls.over = 0;
        if ((walls.open & Sides.Walls) > 0) walls.over += 1;
        switch (walls.open & Sides.Left)
        {
            case 0:
                walls.over += 2;
                break;
            default:
                walls.over += 4;
                break;
        }
        walls.given = Or(walls.open & Sides.Walls);
        walls.zero = Or(walls.open, Sides.Top) == Sides.All ? NoSides() : Or(walls.open, Sides.Right);
        if (NoSides() == 0) walls.over += 8;
    }

    static Sides Or(Sides a, Sides b = Sides.Bottom) => a | b;

    static Sides NoSides()
    {
        return 0;
    }
}
