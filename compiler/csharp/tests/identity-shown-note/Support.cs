// What the example in examples.md names and doesn't show: its event, the scene,
// a Health made and something that hits it. The example itself is Health.cs, text for text
// (the test compares them), its hints named on its lines.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

public struct Hit : IEvent { public int damage; }
public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Health());
    }

    [Simulate]
    static void Hurt(in Health health, Entity entity, in Time time)
    {
        if (time.tick % 5 == 0)
            entity.Send(new Hit { damage = 4 });
    }
}
