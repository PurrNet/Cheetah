// Queries in the simulated identity spelling: FindAll<T>() in a foreach, a row struct for rows of several
// components, a parameter's own filters, [Previous], .Indexed() and .Parallel(). threads.expected pins what purrc
// says of each method's threads.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Finds", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
public struct Marked : IComponent { }
public struct Cloaked : IComponent { }
public struct Spotted : IEvent { public Radar by; }
public struct Died : IEvent { }

public struct Score : ISingleton
{
    public int points;
    public float elapsed;
    public float now;
}

// Rows of several components are a row struct, an identity's class among them; [Previous] is the tick's start
public struct Moving : IRow
{
    public Entity entity;
    public Enemy enemy;
    [Previous] public Body body;
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Enemy { at = new Vector3(1, 0, 0) }, new Body(), new Marked());
        Spawn(new Enemy { health = 3 }, new Body { velocity = new Vector3(0, 1, 0) });
        Spawn(new Radar());
    }

    // A parameter's filters are added to its row struct's
    [Simulate]
    static void Tally([With<Marked>, Without<Cloaked>] Query<Moving> marked, ref Score score)
    {
        foreach (var row in marked)
        {
            if (row.enemy.IsDead()) continue;
            score.points += row.enemy.health + (int)row.body.velocity.x;
        }
    }

    // A static method's loop that changes its rows, which a query's are not: each change through the World, by the
    // row's entity, and so each read. No hint: the method is handed no entity, so it runs once a tick and has no
    // threads to lose (the same loop in an identity's method is PCS0907: Radar.Mend)
    [Simulate]
    static void Heal()
    {
        foreach (var enemy in FindAll<Enemy>())
        {
            if (enemy.IsDead()) continue;
            enemy.health += 1;
        }
    }

    // `.Parallel()` asks for the loop on threads: an error where its body can't be
    [Simulate]
    static void Reap()
    {
        foreach (var enemy in FindAll<Enemy>().Parallel())
        {
            if (!enemy.IsDead()) continue;
            enemy.entity.Send(new Died());
        }
    }
}
