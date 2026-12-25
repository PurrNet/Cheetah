using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Purr Arena (C#)", tickRate = 60, hostMigration = true)]

public struct Main : IScene { }

public static class ArenaBootstrap
{
    [On<Events.Spawned>, With<Main>]
    static void SetupScene(Events.Spawned e)
    {
        foreach (var _ in FindAll<Arena>())
            return;
        Spawn(new Arena());
        Spawn(new Target());
        Spawn(new Crate());
    }
}

public struct Damaged : IEvent
{
    public int Amount;
    public Player From;
}

public struct Scored : IEvent
{
    public int Points;
}

public struct Restarted : IEvent
{
}
