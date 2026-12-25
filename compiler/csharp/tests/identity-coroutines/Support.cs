// The scene of the coroutines' test. It has no twin in static methods: a static `async PurrTask` function is handed
// its components by value, which C# gives it no way to change (`ref` isn't allowed there), so a coroutine that
// changes its own fields has no static spelling. The handlers that wait have one: identity-clock.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Coroutines", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Arena.Reloader(), new Arena.Turret());
        Spawn(new Arena.Flasher());
    }
}
