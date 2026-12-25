// identity-waypoints in the other spelling: each moment heard by an [On<T>] method of a name of its own, a tick a
// [Simulate] one, in place of a method named for Unity's message. spelling.txt: its schedule is that one's but for names.

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Waypoints", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Level : SimulatedIdentity
{
    public GameObject route, creep;

    [On<Events.EarlySpawned>]
    public void OnEarlySpawned(Events.EarlySpawned e)
    {
        Instantiate(route);
        Instantiate(creep);
    }
}
