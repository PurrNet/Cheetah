// A function handed another object's component is handed that component's entity too.
// A Station hands other objects' Bags to
// a static function and one that hands it on, a plain class's method, a ScriptableObject's and a method of its own,
// each called in the Edit of that Bag's entity; a Pack hands its own. Each Bag method called through them plays a
// shown line, sends an event to its own entity or destroys it: compiler/tests/e2e/identity_handed_entity_test.c runs
// it and checks each is the Bag's object, not the Station's.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A function handed another object's component", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// What a Bag sends its own entity when it runs out
public struct Emptied : IEvent { public int by; }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var sack = Spawn(new Bag { count = 5 }).GetComponent<Bag>();
        var crate = Spawn(new Bag { count = 9 }).GetComponent<Bag>();
        var junk = Spawn(new Bag()).GetComponent<Bag>();
        Spawn(new Station { bag = sack, store = crate, trash = junk });
        Spawn(new Pack(), new Bag { count = 50 });
    }
}
