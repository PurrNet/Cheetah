// What the examples in examples.md leave out: the scene and who owns what
// is in it. The other files are those examples to the letter. ../devices is the same game written by hand
// in static methods that take `Devices`, as a person writes it: its schedule must be this one's (twin.txt).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Input", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Mover(), new Transform(), new Owner { player = joined.player });
        Spawn(new Driver(), new Owner { player = joined.player });
        Spawn(new Turret(), new Owner { player = joined.player });
        Spawn(new Crosshair());
    }
}

// The Unity package's runner, as far as the examples' plain C# names it (unity/dev.purrnet.cheetah/Runtime/
// PurrRunner.Input.cs: `public static PurrRunner current`, `public bool SetInput<T>(T input)`): the running game, and
// its input set from a MonoBehaviour. It is no part of what the lowering compiles against, and nothing here runs
namespace PurrNet.Cheetah.Unity
{
    public sealed class PurrRunner : UnityEngine.MonoBehaviour
    {
        public static PurrRunner current => null;
        public bool SetInput<T>(T input) where T : struct => false;
    }
}
