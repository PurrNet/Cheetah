// How many entities FindAll<T>() finds, read as `.Count` in simulated code: what `.Count()` counts, a loop over the
// query, as Purr's query has no count of its own (Rocks.cs)

using PurrNet.Cheetah;
using UnityEngine;

[assembly: Settings(title = "Rocks", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Rock : SimulatedIdentity
{
    public int size = 1;

    [On<Events.PlayerJoined>]
    static void Arrive(Events.PlayerJoined joined)
    {
        Spawn(new Rock());
        Spawn(new Rocks());
    }
}
