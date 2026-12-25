using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

// A static of a simulated class that the simulation's code uses is the match's (../identity-statics): what plain C#
// then changes of it is this machine's alone, and refused (PCS0506). A static of a class that is no simulated one is
// this machine's memory, and code the simulation runs is refused where it reads or changes it (PCS0530). A static
// class's field, the static spelling's own, is refused where it is declared (PCS0020). A `const` and a
// `static readonly` are constants, and fine.
public class Counts : SimulatedIdentity
{
    public int laps;
    static int everyone;
    const int Most = 5;
    static readonly int Least = 1;
    public static Counts Fastest { get; private set; }

    [Simulate]
    void Run()
    {
        laps += Least;
        if (laps > Most) laps = 0;
        everyone += 1; // expect: PCS0931
        if (Counts.everyone > 3) laps = 0;
        Fastest = this;
        Bump();
    }

    // What a simulated method calls is the simulation's code too
    void Bump() => everyone++; // expect: PCS0931

    // An amount read from an array in the statement that adds it: the hint says the local to take it into
    public int[] fees;

    [Simulate]
    void Pay() => everyone += fees[laps]; // expect: PCS0931

    // A change handler runs once for each change, on no threads: its change of a static is no thread's hint
    [OnChanged(nameof(everyone))]
    static void Crowded(int now)
    {
        if (now > 10) everyone = 0;
    }

    // Another class's static, from a command and a handler; a [View] is plain C#, which sets it as `Update` does
    [Command]
    public void Restart([Sender] PlayerID sender = default) => laps = Scoreboard.shown; // expect: PCS0530

    [On<Events.EarlySpawned>]
    void Born(Events.EarlySpawned spawned) => laps = Scoreboard.Cap + Tallies.Stride + Tallies.Limit;

    [View]
    void Show() => Scoreboard.shown = laps;

    // Plain C# can't change the match's statics. It reads them as written: Unity's side stores the match's value into
    // the C# static before any Update, so nothing is said of a read
    void Update()
    {
        everyone += 1; // expect: PCS0506
        Fastest = null; // expect: PCS0506
        Scoreboard.shown = everyone;
    }
}

// A class of plain C#
public class Scoreboard
{
    public static int shown;
    public const int Cap = 4;
}

public static class Tallies
{
    public static int kills; // expect: PCS0020
    public static int Best { get; set; }
    public const int Stride = 2;
    public static readonly int Limit = 10;

    [Simulate]
    static void Tally(ref Counts counts)
    {
        counts.laps += kills;
        Best = counts.laps; // expect: PCS0530
    }
}
