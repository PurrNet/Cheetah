// Unity's messages of an object the simulation turns off and on:
// `OnDisable` as it is turned off and `OnEnable` as it is turned on, once a turn and only where it changes,
// in Unity's order; an object made off woken as it is first turned on (`Awake`, `OnEnable`, then `Start`), and none
// of them sent one destroyed before; its coroutines stopped as it is turned off, and its later calls kept.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Turns", tickRate = 30, maxPlayers = 1)]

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
        var a = Spawn(new Lit { mark = 1 }).GetComponent<Lit>();
        var b = Spawn(new Lit { mark = 2 }).GetComponent<Lit>();
        var c = Spawn(new Lit { mark = 3 }).GetComponent<Lit>();
        Spawn(new Switcher { a = a, b = b, c = c });
    }
}
