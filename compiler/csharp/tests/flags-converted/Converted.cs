// A value C# converts to an enum that is not its constant 0: a struct of the game's with a conversion of its own.
// C#'s 0 where an enum goes is written as the enum's zero (../identity-flags); nothing else is, so this value isn't
// taken for a 0. The conversion itself is refused where it is used, with the method to write (PCS0154).

using System;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[Flags]
public enum Sides { None = 0, Left = 1, Right = 2, Top = 4 }

public struct Main : IScene { }

public struct Pick
{
    public int which;

    public static implicit operator Sides(Pick pick) => pick.which == 0 ? Sides.Left : Sides.Top;
}

public class Converted : SimulatedIdentity
{
    public Sides sides;
    public Pick pick;

    [Simulate]
    void Run()
    {
        sides = pick; // expect: PCS0154
        if (sides == pick) sides |= Sides.Right; // expect: PCS0154
    }
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Converted());
    }
}
