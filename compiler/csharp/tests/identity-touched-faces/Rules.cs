// The physics' events heard by a simulated class in our own terms:
// a ball falls on a floor; the ball hears Touched, Parted and Hit in handlers marked for each ([On<Events.Touched>],
// [On<Events.Parted>], [On<Events.Hit>]), the floor hears Touched under a name of its own.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Touched by interface", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(10, 1, 10) });
        Spawn(new Ball(), new Body { position = new float3(0, 3, 0), mass = 1 }, new Sphere { radius = 0.5f });
    }
}
