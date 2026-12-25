// The order the simulation's methods run in between files. Methods that touch the same things run in the order they
// are written, and the files are read in the order of their paths from the project's folder: folder by folder, each
// name a character at a time with A to Z as a to z, a name that is the start of another first. Here every method
// changes one singleton, so each waits for the one before, and the digits it leaves say the order: 1234567.
//
//   effects/Glow.cs    1   `effects` is before `Enemies`: f is before n, and the case of the E decides nothing
//   Enemies/Orc.cs     2
//   Game.cs            3   a file among the folders, by its name
//   Unit/Stats.cs      4   the folder `Unit` is the start of the name `Unit.cs`
//   Unit.cs            5 6 a file's methods as they are written
//   Units/Archer.cs    7
//
// The test's driver hands the files over in another order (by the characters' codes: `Enemies` first), as a compile
// may: the Purr is the same.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Order", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Trace : ISingleton
{
    public int steps;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Glow());
        Spawn(new Orc());
        Spawn(new Stats());
        Spawn(new Unit());
        Spawn(new Archer());
    }

    [Simulate]
    static void Third(ref Trace trace) => trace.steps = trace.steps * 10 + 3;
}
