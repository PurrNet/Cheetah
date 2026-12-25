// A change through a reference in a loop, written in an Edit where everything that names the entity is in scope and
// has the value C# reads: inside the loop where the entity reads the `for`'s own variable or a counter the loop moves
// on, and around the whole loop where it reads neither. compiler/tests/e2e/identity_loop_edits_test.c runs it.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Changes through references in loops", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { mark = 1 }).GetComponent<Unit>();
        var b = Spawn(new Unit { mark = 2 }).GetComponent<Unit>();
        var c = Spawn(new Unit { mark = 3 }).GetComponent<Unit>();
        var d = Spawn(new Unit { mark = 4 }).GetComponent<Unit>();
        var spare = Spawn(new Unit { mark = 5 }).GetComponent<Unit>();
        Spawn(new Squad { units = new[] { a, b, c, d }, spare = spare });
    }
}
