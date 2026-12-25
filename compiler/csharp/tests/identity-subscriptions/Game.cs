// Plain-C# event subscriptions (PurrEvents.Subscribe<T> / identity.Subscribe<T>) and local lifecycle handlers
// ([On<Events.Spawned|Destroyed|Shown|Hidden>, Local]) lowered together.
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public struct Hit : IEvent
{
    public int amount;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Fighter());
    }

    [Simulate]
    static void Tick(in Fighter fighter, Entity entity, in Time time)
    {
        if (time.tick == 2)
            entity.Send(new Hit { amount = 5 });
    }
}
