using Godot;
using PurrNet.Cheetah;

public struct Main : IScene { }

public static class Setup
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Fill()
    {
        Match.Spawn(new Lever());
        Match.Spawn(new Player());
        Match.Spawn(new Door());
    }
}
