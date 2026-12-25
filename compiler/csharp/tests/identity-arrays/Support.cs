// The scene the arrays' fixture runs in, and what is in it. This game is run: purrc_e2e_identity_arrays_run compiles
// what it lowers to and compares what each method leaves with what C# gives for the same scene, worked out by hand
// (compiler/tests/e2e/identity_arrays_run_test.c).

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
        var first = Spawn(new Post { id = 1 }, new Transform { localPosition = new float3(1, 0, 0) }).GetComponent<Post>();
        var second = Spawn(new Post { id = 2 }, new Transform { localPosition = new float3(0, 2, 0) }).GetComponent<Post>();
        Spawn(new Lanes
        {
            waves = new[] { new Wave { count = 2, bonus = new[] { 1, 2 } }, new Wave { count = 4, rate = 2f } },
            waypoints = new[] { first.transform, second.transform },
        });
        var far = Spawn(new Depot { total = 10 }).GetComponent<Depot>();
        Spawn(new Depot
        {
            bins = new[] { new Bin { count = 1 }, new Bin { count = 5, label = "last" } },
            neighbours = new[] { far },
            crates = new[] { far.gameObject, first.gameObject },
            rows = new[] { new[] { 1, 2, 3 }, new[] { 4 } },
            list = new List<int> { 7, 8 },
            next = far,
        });
        Spawn(new Yard());
    }
}
