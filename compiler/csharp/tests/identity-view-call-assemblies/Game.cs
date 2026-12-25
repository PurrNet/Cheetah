// The game this folder's class runs in: a bell of the other assembly's, and the ringer that pulls it.
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var bell = Spawn(new Kit.Bell()).GetComponent<Kit.Bell>();
        Spawn(new Ringer { bell = bell });
    }
}
