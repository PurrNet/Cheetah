using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        for (int i = 0; i < 4; i++) Spawn(new Orc { hp = 10 - i * 3, rage = i });
        Spawn(new Elf { hp = 3 });
        Spawn(new Watcher());
        Spawn(new Healer());
    }
}
