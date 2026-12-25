// Where a flags value in the simulation is not C#'s: it holds the bits its members have and no other. Each number
// here is one C# gives another way, and compiler/tests/e2e/identity_flags_test.c holds both: the simulation's, and
// beside it what C# gives for this file (compiler/tests/e2e/identity_flags_csharp.h).

using PurrNet.Cheetah;

public class Strays : SimulatedIdentity
{
    public Sides held = Sides.Left;
    public int seventeen = 17;
    public int others, kept, text, every;

    [Simulate]
    void Differ()
    {
        // Every bit together, which is how "every flag" is written in a line of code: every member, 1073741831.
        // C#'s is the number itself, -1 (`HasFlag` and `&` answer the same of both)
        every = (int)(Traits)(-1);
        // `~`: the other members, 14. C#'s is every other bit of the byte, 254
        others = (int)~held;
        // A number with a bit no member has (16): the bit is dropped, and the value is Left, 1. C# keeps it, 17
        kept = (int)(Sides)seventeen;
        // An enum with no [Flags] that is joined is flags all the same, and its text names its members: "Red, Blue",
        // nine letters. C#'s is the number until the enum is marked, "3", one
        text = (Team.Red | Team.Blue).ToString().Length;
    }
}
