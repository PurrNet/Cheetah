using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Static bodies", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Beacon(), new Transform { localPosition = new float3(2, 0, 0) });
        Spawn(new Climber(), new Body { position = new float2(0, -20) }, new Box());
    }
}
