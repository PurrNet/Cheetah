// A struct a list gives is a copy in C#: its own method called on `marks[0]` changes the copy, and the list's is as
// it was. A game with data classes has its classes' elements taken out, changed and put back, and a struct's own
// change is none of that: the line would change nothing, in C# too, and is refused.

using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Copies", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Thing
{
    public int count;
    public string name = "";
}

public struct Mark
{
    public int n;
    [Default("")] public string label;

    public void Bump()
    {
        n++;
        label = "bumped";
    }
}

public struct Keeper : IComponent
{
    public List<Mark> marks;
    public List<Thing> things;
    public int seen;
}

public static class Copies
{
    [Simulate]
    static void Keep(ref Keeper keeper)
    {
        if (keeper.marks.Count == 0 || keeper.things.Count == 0) return;
        // A class's is the one kept, and its text is the element taken out and put back
        keeper.things[0].name = "kept";
        // A struct's is a copy: C# changes nothing the list keeps
        keeper.marks[0].Bump(); // expect: PCS0401
        keeper.seen = keeper.marks[0].n;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Keeper { marks = new List<Mark> { new Mark { n = 1 } }, things = new List<Thing> { new Thing { count = 1 } } });
    }
}
