// The game this folder's classes run in: a knight, struck every fourth tick, and a crate.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Damage : IEvent { public int amount; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Knight());
        Spawn(new Crate());
    }

    [Simulate]
    static void Strike(in Knight knight, Entity entity, in Time time)
    {
        if (time.tick % 4 == 0)
            entity.Send(new Damage { amount = 3 });
    }
}
