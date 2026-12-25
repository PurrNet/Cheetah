// A method of its own that a method called for another entity calls:
// `mole.Hit(1)` from a Hammer, where Hit calls Fall, which reads the Mole's place in the
// world. Fall is handed what Hit is, a copy of the Mole's Transform, and asks the World for the place.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A method of its own, through another's", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mole = Spawn(new Mole { hp = 3 }).GetComponent<Mole>();
        Spawn(new Hammer { target = mole });
    }
}
