// C# events between simulated scripts, where they meet objects and scripts turned off:
// a subscription made in `OnEnable` and taken off in `OnDisable`, as Unity's scripts
// do, which an object turned off and on again runs (the two messages' copies under the turn's events lower the `+=` and
// the `-=` as their first copy does); and a script whose `enabled` is false, whose method subscribed is still called,
// as C# calls it (`enabled` stops Unity's messages, not a delegate). And `Enabled` and `Disabled` heard through their
// interfaces, on the Lamp's object (Glimmer.cs).
//
// compiler/tests/e2e/identity_events_turned_test.c runs the Purr this lowers to, tick by tick.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Turned", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var bell = Spawn(new Bell()).GetComponent<Bell>();
        var lamp = Spawn(new Lamp { bell = bell }, new Glimmer()).GetComponent<Lamp>();
        Spawn(new Sleeper { bell = bell });
        Spawn(new Switcher { lamp = lamp });
    }
}
