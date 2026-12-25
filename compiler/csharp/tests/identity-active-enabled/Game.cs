// Unity's `enabled` of a script the simulation turns off and on:
// its own and another's through a reference, by a value, read as `enabled` and `isActiveAndEnabled`. A
// script that is off runs no `Update`, and its object's other scripts go on; `OnDisable` as it is turned off and
// `OnEnable` as it is turned on, once a turn and only where it changes; its coroutines go on, as Unity's do; one saved
// off (e2e/identity_active_enabled_baked.purr, as the bake makes it) wakes, and starts as it is first turned on.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Scripts", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// The order the messages ran in (`next`), and what was sent as objects went
public struct Stamps : ISingleton
{
    public int next, disables, destroyed;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Glow { mark = 1 }, new Body()).GetComponent<Glow>();
        var b = Spawn(new Glow { mark = 2 }, new Body()).GetComponent<Glow>();
        var c = Spawn(new Glow { mark = 3 }, new Body()).GetComponent<Glow>();
        Spawn(new Glow { mark = 6 }, new Body());
        Spawn(new Toggler { a = a, b = b, c = c });
    }
}
