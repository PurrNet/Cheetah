// The match's own time scale: `Match.timeScale` set in the
// simulation's code pauses and slows the match on every machine. A pause menu's buttons are commands a player sends;
// Update runs every tick with `Match.deltaTime` scaled, FixedUpdate only in the ticks the scale gives the fixed step,
// and the waits count the match's scaled time. Run by compiler/tests/e2e/identity_time_scale_test.c.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Time scale", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Menu());
        Spawn(new Ticker());
        Spawn(new Waiter());
        Spawn(new Fuse());
        Spawn(new Stopwatch());
        Spawn(new Stepper());
    }
}
