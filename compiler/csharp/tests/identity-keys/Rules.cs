// A key set in the Inspector: a `KeyCode` field of a
// simulated class read as a key is the keys it is given by name, the one it is declared with and those the code gives
// it, and the input sends those keys alone. In a Unity project the build adds the keys the Inspector gives its objects.
//
// compiler/tests/e2e/identity_keys_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Keys", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Arrivals : ISingleton
{
    public int count;
}

public static class Rules
{
    // Each player's door; the first player's opens with G, a key the code gives the field where the object is made,
    // and a Lever nobody owns pulls it
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined, ref Arrivals arrivals)
    {
        var door = Spawn(new Door { useKey = arrivals.count == 0 ? KeyCode.G : KeyCode.E }, new Owner { player = joined.player }).GetComponent<Door>();
        if (arrivals.count == 0)
            Spawn(new Lever { door = door });
        arrivals.count += 1;
    }
}
