// What an enum of flags is refused for, each with what to write (says.expected has the words): a type the
// simulation's enum isn't stored as, a member with the sign's bit, a constant with a bit no member has, a HasFlag
// asked with another enum's member, and the operators on an enum that is not the game's.

using System;
using PurrNet.Cheetah;

// Each is an int's worth or less: the message says to store it as one
[Flags]
public enum Signed : sbyte { A = 1, B = 2 } // expect: PCS0023

[Flags]
public enum Short : short { A = 1, B = 2 } // expect: PCS0023

[Flags]
public enum Unsigned : uint { A = 1, B = 2 } // expect: PCS0023

public enum Long : long { A = 1, B = 2 } // expect: PCS0023

// ...and these have a member an int doesn't hold: flags past the 31 an enum has, and a plain member past an int
[Flags]
public enum Longest : ulong { A = 1, B = 2, Far = 1UL << 40 } // expect: PCS0023

public enum Wide : long { Near = 1, Far = 5000000000 } // expect: PCS0023

// "Every flag" written as a negative number, three ways: the members joined say it
[Flags]
public enum Everything
{
    None = 0,
    A = 1,
    B = 2,
    All = -1, // expect: PCS0152
    Rest = ~0, // expect: PCS0152
    Top = 1 << 31, // expect: PCS0152
}

[Flags]
public enum Doors { Front = 1, Back = 2, Side = 4 }

public enum Kind { One, Two }

// With no [Flags], each worked on one way alone, and each kept as flags all the same: the hint says where
public enum ByOr { A = 1, B = 2 } // expect: PCS0913

public enum BySet { A = 1, B = 2 } // expect: PCS0913

public enum ByNot { A = 1, B = 2 } // expect: PCS0913

public enum ByHas { A = 1, B = 2 } // expect: PCS0913

public struct Held : IComponent
{
    public ByOr byOr;
    public BySet bySet;
    public ByNot byNot;
    public ByHas byHas;
    public Signed signed;
    public Short @short;
    public Unsigned unsigned;
    public Long @long;
    public Longest longest;
    public Wide wide;
    public Everything everything;
    public Doors doors;
    public Kind kind;
    public int number;
}

public static class FlagsMistakes
{
    [Simulate]
    static void Strays(ref Held held)
    {
        // A constant with a bit no member has: C# keeps it, the simulation's flags would drop it
        held.doors = (Doors)8; // expect: PCS0153
        held.doors = (Doors)(1 | 16); // expect: PCS0153
        // ...where every bit together is every member, and a number worked out while it runs is taken as it comes
        held.doors = (Doors)(-1);
        held.doors = (Doors)held.number;
        // HasFlag asks for members of the value's own enum
        if (held.doors.HasFlag(Kind.Two)) held.number++; // expect: PCS0151
    }

    [Simulate]
    static void Unmarked(ref Held held)
    {
        held.byOr = ByOr.A | ByOr.B;
        held.bySet |= BySet.A;
        held.byNot = ~held.byNot;
        if (held.byHas.HasFlag(ByHas.A)) held.number++;
    }

    // .NET's own [Flags] enum is no enum of the game's: the simulation doesn't keep its values
    [Simulate]
    static void Others(ref Held held)
    {
        if ((AttributeTargets.Class | AttributeTargets.Field) == AttributeTargets.All) held.number++; // expect: PCS0151
        if ((AttributeTargets.Class & AttributeTargets.Field) != 0) held.number++; // expect: PCS0151
        if (~AttributeTargets.Class == AttributeTargets.All) held.number++; // expect: PCS0151
        if (AttributeTargets.All.HasFlag(AttributeTargets.Field)) held.number++; // expect: PCS0151
    }
}
