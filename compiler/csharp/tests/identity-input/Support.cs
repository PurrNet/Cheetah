// Unity's `Input` and the Input System's devices in simulated code:
// every form once. A read is a read of the simulation's `Devices`, which the method is handed with no parameter
// written: those of the player who owns the object, and the host's for an object nobody owns. The game's input
// sends what the code reads of them and nothing else.
//
// compiler/tests/e2e/identity_input_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Input", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Hit : IEvent
{
    public int amount;
}

public static class Game
{
    // One of each that nobody owns: what reads the devices for it reads the host's
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Player());
        Spawn(new Pad());
        Spawn(new Keys());
    }

    // ...and a player's own
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Player(), new Owner { player = joined.player });
        Spawn(new Pad(), new Owner { player = joined.player });
    }
}
