// The screen's fingers in simulated C#: `Input.touchCount`,
// `Input.GetTouch(i)`, `Input.touches` and a touch's `phase`, `fingerId` and `deltaPosition`, and the Input System's
// `Touchscreen.current`, read from the simulation's touch screen (`devices.touchscreen`) of the player who owns the
// object. A finger's place on the screen is this machine's: asked of `Camera.main` it is a field of the player's
// input (identity-fingers.screen.expected), and a [View] method reads it as it is.
//
// compiler/tests/e2e/identity_fingers_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Fingers", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    // Each player's painter and swiper, which read that player's touch screen
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Painter(), new Owner { player = joined.player });
        Spawn(new Swiper(), new Owner { player = joined.player });
    }
}
