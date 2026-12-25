// The project's own Input Manager: a name the
// C# reads by is read from ProjectSettings/InputManager.asset, every entry the project gives it, by its buttons, its
// axis, its dead zone, its sensitivity and whether it is inverted. In a Unity project the build reads the file and
// writes the same functions.
//
// compiler/tests/e2e/identity_axes_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Axes", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    // Each player's racer, which reads that player's devices
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Racer(), new Owner { player = joined.player });
    }
}
