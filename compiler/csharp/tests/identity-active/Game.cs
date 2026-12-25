// An object turned off and on by the simulation, as Unity has it:
// `SetActive`, `activeSelf` and `activeInHierarchy` of its own object, through a reference and of a field;
// its [Simulate] and [View] methods not run while it is off; its fields, methods and references as they were; and
// the searches, which find the objects that are on unless told otherwise.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var blinker = Spawn(new Blinker()).GetComponent<Blinker>();
        var lamp = Spawn(new Lamp()).GetComponent<Lamp>();
        Spawn(new Partner { blinker = blinker, lamp = lamp.gameObject });
        Spawn(new Counter());
        Spawn(new Sleeper());
    }
}
