// The scene, as Unity's bake would spawn it: the walker, the score and a coin a unit to the right. Simulated already,
// and not chosen (chosen.txt): compiled beside the scripts ported, and never changed.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Port", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var walker = Spawn(new Mover()).GetComponent<Mover>();
        var score = Spawn(new Score()).GetComponent<Score>();
        Spawn(new Pickup { walker = walker, score = score }, new Transform { localPosition = new float3(1, 0, 0) });
    }
}
