using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Spawns", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    // Static code makes entities the same way: the lines after the Spawn are its values
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Spawner(), new Body());
        first.GetComponent<Spawner>().at = new Vector3(0, 1, 0);
        first.GetComponent<Body>().velocity = Vector3.up;
    }
}
