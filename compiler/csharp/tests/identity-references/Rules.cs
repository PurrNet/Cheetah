// The reference examples as simulated identities, a class a file as
// Unity wants its scripts. Its twin, in static methods, is ../references, and twin.txt has the test compare their
// schedules: a reference is an Entity, what is read through it a read through the World, and what is changed an Edit.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "References", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Hit : IEvent { public int damage; }

public struct Arena : ISingleton
{
    public Vector3 center;
    [Default(10f)] public float radius;
}

public struct Placed : IRow
{
    public Entity entity;
    public PurrNet.Cheetah.Builtins.Transform transform;
}

// Code that belongs to no one object: the static spelling
public static class Rules
{
    // A reference is set from the entity a Spawn gives, by the identity it is typed as
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Health(), new Body { velocity = new Vector3(1, 0, 0) }, new Fighter());
        Spawn(new Turret { target = mark.GetComponent<Health>(), power = 3 });
        Spawn(new Chaser { target = mark.GetComponent<Body>(), speed = 2 });
    }

    [Simulate]
    static void Ring([With<Fighter>] Query<Placed> rivals, in Arena arena)
    {
        foreach (var r in rivals.Parallel())
        {
            if (Vector3.Distance(r.transform.localPosition, arena.center) < arena.radius) continue;
            r.entity.Send(new Hit { damage = 1 });
        }
    }
}
