using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public static class Rules2D
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Target2D(), new Body { position = new float2(5, 0) }, new Box { size = new float2(1, 1) },
            new Transform { localPosition = new float3(5, 0, 0) });
        Spawn(new Shooter2D(), new Owner(), new Transform());
    }
}
