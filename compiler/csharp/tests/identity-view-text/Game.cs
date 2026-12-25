// The game this folder's class runs in: two heralds, rivals.
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Herald()).GetComponent<Herald>();
        Spawn(new Herald { title = "Rival", rival = first });
    }
}
