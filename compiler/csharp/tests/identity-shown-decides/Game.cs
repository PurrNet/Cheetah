// The game the two lamps are in: one of each, raised every third tick and the lantern widened every tenth.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Raised : IEvent
{
    public int by;
}

public struct Widened : IEvent
{
    public int to;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Lamp());
        Spawn(new Lantern());
    }

    [Simulate]
    static void Raise(in Lamp lamp, Entity entity, in Time time)
    {
        if (time.tick % 3 == 0)
            entity.Send(new Raised { by = 1 });
    }

    [Simulate]
    static void Widen(in Lantern lantern, Entity entity, in Time time)
    {
        if (time.tick % 3 == 0)
            entity.Send(new Raised { by = 1 });
        if (time.tick % 10 == 0)
            entity.Send(new Widened { to = 10 + time.tick });
    }
}
