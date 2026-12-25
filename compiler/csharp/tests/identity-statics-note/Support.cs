// What the examples in examples.md leave out: the scene
// and what is in it. The other files are those examples to the letter. ../statics is the same game
// written by hand in static methods, with the singletons and the query a person would write: its schedule must be
// this one's (twin.txt).

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Statics", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new GameManager());
        Spawn(new Coin { worth = 2 });
        Spawn(new Door());
        Spawn(new Creep { at = new Vector3(1, 0, 0) });
        Spawn(new Creep { at = new Vector3(9, 0, 0) });
        Spawn(new Tower());
        Spawn(new Pickup());
        Spawn(new Haunt());
        Spawn(new Ghost());
        Spawn(new Ghost());
    }
}
