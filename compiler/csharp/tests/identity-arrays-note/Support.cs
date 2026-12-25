// What the examples in examples.md leave out: the scene and
// what is in it. The other files are those examples to the letter. ../arrays is the same game written by
// hand with lists in static methods, as a person writes it: its schedule must be this one's (twin.txt).

using System.Collections.Generic;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Arrays", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public class Post : SimulatedIdentity
{
    public int id;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var post = Spawn(new Post { id = 1 }, new Transform { localPosition = new float3(1, 0, 0) }).GetComponent<Post>();
        Spawn(new Spawner
        {
            rounds = new[] { new Round { count = 2 }, new Round { count = 4, rate = 2f } },
            waypoints = new[] { post.transform },
        });
        Spawn(new Board { scores = new[] { 1, 2 }, best = new int[1] });
    }
}
