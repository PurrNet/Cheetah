// Where a GameObject of a simulated class is Unity's own object and where it is the entity it is of, in one class
// (Lamp.cs): a field only shown lines and plain methods name stays Unity's and its lines are shown lines; one a
// line of the simulation's reads is an Entity in every line.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Objects shown", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Mark()).GetComponent<Mark>();
        Spawn(new Lamp { target = mark.gameObject, socket = mark.transform });
    }
}
