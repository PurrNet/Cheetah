// Reads of another entity through a reference, made once. As it is written, `target.health + target.armor` reads the
// target's Enemy twice, and a method that reads three of its fields in three lines reads it three times: each a
// lookup of the entity and a copy of its component. The lowering makes them one read wherever nothing between them
// can change what they read.
//
// Lone, Pair, Trio and Guarded are the shapes that are timed (compiler/tests/e2e/identity_reads_run_test.c, which
// runs what this folder lowers to); Reader has each case of the rule once, and Link the one that takes a reference
// to the class's own kind.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Reads", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// How many of each timed shape there are to be, and how many were made: a few for the test, thousands where the
// reads are timed
public struct Crowd : ISingleton
{
    public int each;
    public int made;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var third = Spawn(new Enemy { health = 4, armor = 1, level = 7 });
        var second = Spawn(new Enemy { health = 6, armor = 3, level = 5, next = third.GetComponent<Enemy>() });
        var first = Spawn(new Enemy { health = 9, armor = 2, level = 3, next = second.GetComponent<Enemy>() });
        Spawn(new Reader
        {
            target = first.GetComponent<Enemy>(),
            other = second.GetComponent<Enemy>(),
            walker = first.GetComponent<Enemy>(),
            least = 20,
        });
        // Two links, the second's next the first; the run test makes the first its own next
        var link = Spawn(new Link { turns = 3 });
        Spawn(new Link { turns = 10, next = link.GetComponent<Link>() });
    }

    // The crowd: an enemy, and one of each timed shape whose target it is
    [Simulate]
    static void Fill(ref Crowd crowd)
    {
        while (crowd.made < crowd.each)
        {
            int i = crowd.made;
            crowd.made += 1;
            var enemy = Spawn(new Enemy { health = 10 + i % 7, armor = 1 + i % 3, at = new Vector3(2 + i % 11, 0, i % 5), level = 1 + i % 4 });
            Spawn(new Lone { target = enemy.GetComponent<Enemy>() });
            Spawn(new Pair { target = enemy.GetComponent<Enemy>() });
            Spawn(new Trio { target = enemy.GetComponent<Enemy>() });
            Spawn(new Guarded { target = enemy.GetComponent<Enemy>(), reach = 9 });
        }
    }
}
