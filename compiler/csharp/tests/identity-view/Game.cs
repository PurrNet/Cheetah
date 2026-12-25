// The game this folder's classes run in: two fighters, each struck every fourth tick, and a medic that comes at the
// thirtieth (an entity spawned as the scene starts is spawned before any machine listens) and is wounded every sixth. The suites build it twice, as it
// lowers and with every View deleted, and run the two tick for tick (compiler/tests: purrc_view_lambda_same): a View
// never changes the simulation.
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
        Spawn(new Fighter());
        Spawn(new Fighter { hp = 9 });
    }

    [Simulate]
    static void Call(in Time time)
    {
        if (time.tick == 30)
            Spawn(new Medic());
    }

    [Simulate]
    static void Strike(in Fighter fighter, Entity entity, in Time time)
    {
        if (time.tick % 4 == 0)
            entity.Send(new Damage { amount = 3 });
    }

    [Simulate]
    static void Wound(in Medic medic, Entity entity, in Time time)
    {
        if (time.tick % 6 == 0)
            entity.Send(new Damage { amount = 1 + time.tick % 4 });
    }
}
