// References that say their class: every place a C#
// type that is a simulated class is written is an `Entity<ThatClass>` (a field, a list's and an array's element, a
// map's value, an event's and a struct's field, a command's parameter, a parameter used as a reference, a local, what
// a method gives), and an entity taken for a class is said to be one where what names it doesn't say so already:
// `Entity<Enemy>(x)`. Through the reference an entity that has no Enemy is no entity, so what C# reads as null reads
// as nothing here too. Each form is here once; the classes are a file each, as Unity wants its scripts.

using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Typed references", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

// An event's field
public struct Struck : IEvent
{
    public Enemy by;
    public int damage;
}

// A struct's fields
public struct Pairing
{
    public Enemy first;
    public Enemy second;
}

public static class Rules
{
    // What a Spawn makes with an Enemy is known to be one, and so is a `var` given it and nothing else: nothing is
    // said for `first.GetComponent<Enemy>()`. What it makes without one is said (`Entity<Enemy>(plain)`), and through
    // that reference it is no entity.
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Enemy { health = 9 }, new Body { mass = 2 });
        var second = Spawn(new Enemy { health = 6, next = first.GetComponent<Enemy>() }, new Body { mass = 3 });
        var plain = Spawn(new Body { mass = 5 });
        var spot = Spawn(new Body { mass = 1 }, new Enemy { health = 2 }).GetComponent<Body>();
        Spawn(new Squad
        {
            leader = second.GetComponent<Enemy>(),
            strongest = Spawn(new Enemy { health = 1 }, new Body()).GetComponent<Enemy>(),
            fake = plain.GetComponent<Enemy>(),
            heavy = first.GetComponent<Body>(),
            spot = spot.gameObject,
            anchor = spot.transform,
        });
    }

    // The static spelling takes an Entity, and takes it for a class the same way
    [Command]
    public static void Lead(Entity entity, ref Squad squad, Entity to, [Sender] PlayerID sender = default)
    {
        squad.leader = to.GetComponent<Enemy>();
    }
}
