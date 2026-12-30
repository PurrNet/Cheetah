using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Transform { localPosition = new float3(0, 1, 0) }, new Walker());
        Spawn(new Transform(), new Lamp());
        Spawn(new Transform(), new Blinker());
    }
}
