// What the simulation's code asks of the player's camera and screen:
// each expression of `Camera.main`, the pointer and the screen's size alone is a
// field of the player's input, worked out on the player's machine every frame by what the generator writes
// (identity-screen.screen.expected), and read by the simulation's code from its owner's input as a key is.
//
// compiler/tests/e2e/identity_screen_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Screen", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    // One nobody owns: what it asks of the screen is the host's
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Beacon());
    }

    // ...and each player's own turret, and the objects that keep `Camera.main` in a field
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Turret(), new Owner { player = joined.player });
        Spawn(new Visor(), new Owner { player = joined.player });
        Spawn(new Watcher(), new Owner { player = joined.player });
    }
}
