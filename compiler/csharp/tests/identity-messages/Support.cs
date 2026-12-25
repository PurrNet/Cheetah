// The scene and the count the messages stamp themselves with: `next` is the order each ran in.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Messages", tickRate = 30, maxPlayers = 1)]

public struct Stamps : ISingleton
{
    public int next, disabledAt, destroyedAt, lastAge;
}

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var greeter = Spawn(new Greeter());
        Spawn(new Listener { greeter = greeter.GetComponent<Greeter>() });
    }
}
