// FindAll<T>() of a component struct in simulated code: a query over the component, each row its value, read.
// In an identity's method and a static one, with a row nothing reads, .Parallel(),
// .Indexed() and a chain.

using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Sparks", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
public struct Spark : IComponent { public float heat; public Vector3 at; }
public struct Gone : IEvent { }
public struct Tally : ISingleton { public int hot; public int all; public float heat; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Spark { heat = 2 });
        Spawn(new Spark { heat = 0.5f, at = new Vector3(1, 0, 0) });
        Spawn(new Furnace());
    }

    // A static method's loop, and one whose rows nothing reads
    [Simulate]
    static void Count(ref Tally tally)
    {
        tally.hot = 0;
        tally.all = 0;
        foreach (var spark in Match.FindAll<Spark>())
            if (spark.heat > 1) tally.hot++;
        foreach (var spark in Match.FindAll<Spark>())
            tally.all++;
    }

    // A chain over the rows, and a loop on threads
    [Simulate]
    static void Sum(ref Tally tally)
    {
        tally.heat = Match.FindAll<Spark>().Sum(s => s.heat);
        foreach (var spark in Match.FindAll<Spark>().Parallel())
            if (spark.at.magnitude > 10) Match.Send(new Gone());
    }
}

public class Furnace : SimulatedIdentity
{
    public float total;
    public float far;

    [Simulate]
    void Gather()
    {
        total = 0;
        far = FindAll<Spark>().Count(s => s.heat > 1);
        foreach (var spark in FindAll<Spark>())
        {
            total += spark.heat;
            far = Mathf.Max(far, Vector3.Distance(transform.position, spark.at));
        }
    }
}
