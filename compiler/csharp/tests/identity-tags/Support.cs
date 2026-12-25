// The scene the tags' fixture runs in, and what is in it. This game is run: purrc_e2e_identity_tags_run compiles what
// it lowers to and compares what each method leaves with what the C# says for the same scene, worked out by hand
// (compiler/tests/e2e/identity_tags_run_test.c). An object made by code has no tag until code gives it one, and a
// tag given is the object's from the tick after.

using PurrNet.Cheetah;
using Unity.Mathematics;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Tags", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Totals : ISingleton
{
    public int units;
    public int enemies;
    public int firstHealth;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Unit { health = 3 }, new Transform { localPosition = new float3(3, 0, 0) });
        Spawn(new Unit { health = 1 }, new Transform { localPosition = new float3(0, 4, 0) });
        Spawn(new Unit { health = 0 }, new Transform { localPosition = new float3(0, 0, 5) });
        Spawn(new Hero());
        Spawn(new Seeker());
        Spawn(new Odd());
    }

    // A static method's searches. It is handed no entity, so it runs once a tick: nothing is said of what they cost
    [Simulate]
    static void Count(ref Totals totals)
    {
        totals.units = Object.FindObjectsOfType<Unit>().Length;
        totals.enemies = GameObject.FindGameObjectsWithTag("Enemy").Length;
        Unit first = Object.FindObjectOfType<Unit>();
        totals.firstHealth = first != null ? first.health : -1;
    }
}
