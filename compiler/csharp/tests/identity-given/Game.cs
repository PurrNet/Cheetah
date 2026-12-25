// Calls for another entity wherever C# allows one. What a method takes of its entity (its components, its Transform, the
// tick's clock, the World) is purrc's to find and hand it, so the call is written
// where the C# has it: under `?.` and `??`, on a query's row, in a coroutine that waits for another's, through an
// interface, in code a field or an event holds, as `base.M()`, in a command. compiler/tests/e2e/identity_given_test.c runs
// it.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Calls for another entity", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

// (Its entity isn't asked for: a method called on `row.body` is for it all the same)
public struct BodyRow : IRow
{
    public Body body;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var second = Spawn(new Armored()).GetComponent<Body>();
        var first = Spawn(new Body { next = second }).GetComponent<Body>();
        var siren = Spawn(new Siren()).GetComponent<Siren>();
        Spawn(new Watcher { first = first, second = second, siren = siren });
        Spawn(new Tally());
        Spawn(new Twice());
        Spawn(new Caster());
        Spawn(new Wizard());
        Spawn(new Unit { worth = 3 });
        Spawn(new Unit { worth = 4 });
        Spawn(new Summer());
    }

    // A row's: each body's own `Take`, and its place moved
    [Simulate]
    static void Each(Query<BodyRow> bodies)
    {
        foreach (var row in bodies)
        {
            row.body.Take(2);
            row.body.Shove(1);
        }
    }
}
