// A subscription whose event is only known as it runs: any event of the game's may be what it hears, so each is noted as
// heard. Not one this machine alone sends ([Local]), which it can't hear.
using System;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

namespace Raid_Boss
{
    public struct Boss : IComponent { public int hp; }
    public struct Died : IEvent { public int score; }

    public static class Fight
    {
        public struct Coughed : IEvent { public int times; }

        [On<Events.EarlySpawned>, With<Main>]
        static void Setup() => Spawn(new Boss { hp = 3 });

        [Simulate]
        static void Tick(ref Boss boss)
        {
            boss.hp -= 1;
            if (boss.hp == 0) Send(new Died { score = 5 });
            else Send(new Coughed { times = boss.hp });
        }
    }
}

[Local]
public struct Clicked : IEvent { }

public static class Feed
{
    public static void Hear<T>(Action<T> heard) where T : struct, IEvent
    {
        PurrEvents.Subscribe<T>(heard);
    }
}
