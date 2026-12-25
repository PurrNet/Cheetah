// The player's camera itself, asked by the simulation's code:
// `Camera.main.transform.forward` and the rest are the owner's input, as a ray through the pointer is. However
// many ways the code reads how the camera is turned, the input sends the angles those need, once, and nothing else.
//
// compiler/tests/e2e/identity_screen_camera_run_test.c runs the Purr this lowers to, native and on the web.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Camera", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Walker(), new Owner { player = joined.player });
    }
}
