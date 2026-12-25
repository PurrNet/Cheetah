// Every form a reference to another entity takes in the simulated identity spelling, each lowered to the Purr the
// static spelling would write: a field of an identity's type is an Entity, a read through it a read through the
// World, a change an Edit. threads.expected pins, for each method, whether purrc runs its entities on threads.

using System.Collections.Generic;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Reference forms", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
public struct Score : ISingleton { public int points; }
public struct Armor : IComponent { public int plates; }

// A reference in an event's field
public struct Shot : IEvent
{
    public Enemy victim;
    public int damage;
}

// A reference reached through a query's row
public struct Aimed : IRow
{
    public Entity entity;
    public Tower tower;
}

public struct Foes : IRow
{
    public Entity entity;
    public Enemy enemy;
}

// A struct component holds a reference as an identity does
public struct Leash : IComponent
{
    public Enemy holder;
    public float length;
}

public static class Game
{
    [Simulate]
    static void Pull(in Leash leash, ref Body body)
    {
        if (leash.holder != null && leash.holder.health > 0) body.velocity *= leash.length;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Enemy { health = 20 }, new Body(), new Armor { plates = 2 });
        var second = Spawn(new Enemy { next = first.GetComponent<Enemy>() }, new Body());
        Spawn(new Leash { holder = second.GetComponent<Enemy>(), length = 2 }, new Body());
        Spawn(new Tower { target = first.GetComponent<Enemy>(), other = second.GetComponent<Enemy>(), power = 3 });
        Spawn(new Hangar { guard = first.GetComponent<Enemy>() });
    }

    // A static method reaches a row's references through the World it is handed
    [Simulate]
    static void Count(Query<Aimed> towers, ref Score score)
    {
        foreach (var row in towers)
        {
            if (row.tower.target != null) score.points += row.tower.target.health;
            if (row.tower.other == row.tower.target) score.points += 1;
        }
    }

    // A row's identity is its entity's: what is asked of it beside its fields is asked of the row's entity
    [Simulate]
    static void Rows(Query<Aimed> towers, ref Score score)
    {
        foreach (var row in towers)
        {
            if (row.tower.entity == row.entity) score.points += 1;
            if (row.tower.seen > 100) row.tower.AddComponent<Armor>();
            if (row.tower.target == null) row.tower.entity.Destroy();
        }
    }

    // A view sends a row's command to the row's entity
    [View, Native]
    static void Click(Query<Foes> foes)
    {
        foreach (var row in foes)
        {
            if (row.enemy.health > 50) row.enemy.Stun();
        }
    }

    // A static command's first Entity is the entity it is for; an Entity after it is what the caller sends, which
    // is a reference by any of its identities
    [Command]
    public static void Retarget(Entity entity, ref Tower tower, Entity to, [Sender] PlayerID sender = default)
    {
        tower.other = tower.target;
        tower.target = to.GetComponent<Enemy>();
    }

    [View, Native]
    static void Pick(Query<Aimed> towers)
    {
        foreach (var row in towers)
        {
            if (row.tower.seen > 100) row.entity.Retarget(row.tower.other.entity);
        }
    }

    // A helper that reads the fields of the Enemy it is handed takes the component
    public static int Worth(Enemy enemy) => enemy.health + enemy.armor;

    // One that tests it against null takes the reference, and asks the World
    public static bool Alive(Enemy enemy) => enemy != null && enemy.health > 0;

    // One that changes the Enemy it is handed takes the component, to change
    public static void Weaken(Enemy enemy, int by) => enemy.armor -= by;
}
