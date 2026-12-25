// The game this folder's class runs in: two boids and their trails.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Boid());
        Spawn(new Boid());
        Spawn(new Trails());
    }
}
