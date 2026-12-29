// The reference examples in static methods: the twin of ../identity-references, whose
// schedule must be this one's. A reference is an Entity field here, read through the World and changed in an Edit,
// which is what an identity's `target.value -= power * 2` lowers to.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "References", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Body : IComponent { public float3 velocity; }

public struct Chaser : IComponent
{
    public Entity target;
    public float speed;
}

public struct Fighter : IComponent { }

public struct Health : IComponent { [Default(100)] public int value; }

public struct Hit : IEvent { public int damage; }

public struct Arena : ISingleton
{
    public float3 center;
    [Default(10f)] public float radius;
}

public struct Placed : IRow
{
    public Entity entity;
    public Transform transform;
}

public struct Turret : IComponent
{
    public Entity target;
    public int power;
}

public static class References
{
    [Simulate]
    static void Move(ref Transform transform, in Body body, in Time time) => transform.localPosition += body.velocity * time.dt;

    [Simulate]
    static void Chase(ref Transform transform, in Chaser chaser, in Time time, World world)
    {
        var seen = chaser.target;
        if (!world.HasPrevious<Body>(seen)) return;
        var to = world.GetPrevious<Transform>(seen).localPosition - transform.localPosition;
        transform.localPosition += math.normalizesafe(to) * chaser.speed * time.dt;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var mark = Spawn(new Health(), new Body { velocity = new float3(1, 0, 0) }, new Fighter(), new Transform());
        Spawn(new Turret { target = mark, power = 3 });
        Spawn(new Chaser { target = mark, speed = 2 }, new Transform());
    }

    [Simulate]
    static void Ring([With<Fighter>] Query<Placed> rivals, in Arena arena)
    {
        foreach (var r in rivals.Parallel())
        {
            if (math.distance(r.transform.localPosition, arena.center) < arena.radius) continue;
            r.entity.Send(new Hit { damage = 1 });
        }
    }

    [Simulate]
    static void Shoot(in Turret turret, ref World world)
    {
        if (!world.Has<Health>(turret.target)) return;
        // C# keeps an `in` parameter out of a lambda: what the block takes of the turret is a local first
        int damage = turret.power * 2;
        world.Edit(turret.target, (ref Health health) => { health.value -= damage; });
    }
}
