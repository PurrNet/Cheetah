// C# events between simulated scripts: a method a
// script the simulation runs subscribes to another's event (`enemy.Died += OnEnemyDied;`) is the match's, and a raise
// (`Died?.Invoke(this)`) calls each method subscribed, inside the raise, in the order they were subscribed, for the
// object each was subscribed for. Each form once: through a field that references the publisher, a method of another
// object's (`enemy.Died += watcher.Seen;`), the publisher's own, subscribed twice, `-=` of the last of two, one taken
// off during the raise, a subscriber destroyed before it, one whose object is off, an event with a value, a static
// event, and a HUD's (plain C#) beside them.
//
// compiler/tests/e2e/identity_events_test.c runs the Purr this lowers to, tick by tick, through a copy and a packed
// world as a snapshot and a rollback have them.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Events", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var enemy = Spawn(new Combatant { hp = 10 }).GetComponent<Combatant>();
        var watcher = Spawn(new Watcher { leaveAt = 2 }).GetComponent<Watcher>();
        var echo = Spawn(new Echo()).GetComponent<Echo>();
        Spawn(new TurnManager { enemy = enemy, watcher = watcher, echo = echo });
    }
}
