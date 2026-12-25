// The game this folder's classes run in: a vessel, a kettle and a flask, poured into every fourth tick, the kettle
// heated and the flask shaken.
using PurrNet.Cheetah;
using Time = PurrNet.Cheetah.Builtins.Time;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Vessel());
        Spawn(new Kettle { max = 4 });
        Spawn(new Flask());
    }

    [Simulate]
    static void Pour(Vessel vessel, Entity entity, in Time time)
    {
        if (time.tick % 4 == 0) entity.Send(new Poured { amount = 1 });
    }

    [Simulate]
    static void Heat(Kettle kettle, Entity entity, in Time time)
    {
        if (time.tick % 8 == 0) entity.Send(new Heated { by = 0.5f });
    }

    [Simulate]
    static void Shake(Flask flask, Entity entity, in Time time)
    {
        if (time.tick % 6 == 0) entity.Send(new Shaken());
    }
}
