using Godot;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "KeptAngles2D", tickRate = 60)]

namespace Game;

public struct Main : IScene { }

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e)
    {
        Spawn(new Wheel());
        Spawn(new Hand());
        Spawn(new Saw());
        Spawn(new Walker());
        Spawn(new Plain());
    }
}
