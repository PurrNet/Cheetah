// The twin of ../identity-nulls in static methods, whose schedule must be this one's. What `?.`, `??` and `??=`
// are for a reference is written out as the tests they lower to (`world.Has<T>(entity)`, then the read); what they
// are for a value that may be missing (`int?`) is the same C# in both, since a `T?` is no identity's.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;
using Transform = PurrNet.Cheetah.Builtins.Transform;

[assembly: Settings(title = "Nulls", tickRate = 10, maxPlayers = 1)]

public struct Pair
{
    public int a, b;

    public int Sum => a + b;
}

public struct Main : IScene { }

public struct Token : IComponent { }

public struct Health : IComponent
{
    [Default(5)] public int hp;
    public int age;
    public bool mortal;
    public Entity next;
    public int poked;

    public bool IsDead => hp <= 0;
}

public struct Seeker : IComponent
{
    public Entity target;
    public Entity spare;
    public Entity either;
    public Entity named;
    public int age;

    public int read, next, peek, total;
    public float x, py;
    public bool above, nothing, something, dead, notDead, same, differ, more, isNull, nextThere;
    public int? kept;
    public int? late;
    public int fromLocal, asked, told;

    public int? best;
    public int? worst;
    public Vector3? aim;
    public Pair? pair;
    public int flags, given, sum;
    public float ax, far, length;
    public bool aimed;

    public int half, halfSum, lifted, liftedBoth, minus, found, chained;
    public bool liftedAbove, liftedNull;
    public int? keptSum, keptDeep;

    public int own, ownInline;
    public bool ownAbove;
}

public struct HealthRow : IRow
{
    public Health health;
}

public static class Nulls
{
    [Simulate]
    static void Tick(ref Transform transform, ref Health health, Entity entity)
    {
        health.age += 1;
        transform.localPosition = new Vector3(health.hp, health.age, 0f);
        if (health.mortal && health.age == 3) entity.Destroy();
    }

    static void Hurt(ref Health health, int by) => health.hp -= by;

    static void Poke(ref Health health, int by) => health.poked += by;

    static int Peek(in Health health, int more) => health.hp + more;

    static int Half(int? of) => (of ?? -8) / 2;

    [Simulate]
    static void Count(ref Seeker seeker) => seeker.age += 1;

    [Simulate]
    static void Reads(ref Seeker seeker, World world)
    {
        seeker.read = world.Has<Health>(seeker.target) ? world.Get<Health>(seeker.target).hp : -1;
        seeker.above = world.Has<Health>(seeker.target) && world.Get<Health>(seeker.target).hp > 2;
        seeker.nothing = !world.Has<Health>(seeker.target);
        seeker.something = world.Has<Health>(seeker.target);
        seeker.isNull = !world.Has<Health>(seeker.target);
        seeker.dead = world.Has<Health>(seeker.target) && world.Get<Health>(seeker.target).IsDead == true;
        seeker.notDead = !world.Has<Health>(seeker.target) || world.Get<Health>(seeker.target).IsDead != true;
        seeker.same = world.Has<Health>(seeker.target) ? world.Has<Health>(seeker.spare) && world.Get<Health>(seeker.target).hp == world.Get<Health>(seeker.spare).hp : !world.Has<Health>(seeker.spare);
        seeker.differ = world.Has<Health>(seeker.target) ? !world.Has<Health>(seeker.spare) || world.Get<Health>(seeker.target).hp != world.Get<Health>(seeker.spare).hp : world.Has<Health>(seeker.spare);
        seeker.more = world.Has<Health>(seeker.spare) && world.Has<Health>(seeker.target) && world.Get<Health>(seeker.spare).hp > world.Get<Health>(seeker.target).hp;
        seeker.x = world.Has<Health>(seeker.target) ? world.Get<Transform>(seeker.target).localPosition.x : -1f;
        seeker.next = world.Has<Health>(seeker.target) && world.Has<Health>(world.Get<Health>(seeker.target).next) ? world.Get<Health>(world.Get<Health>(seeker.target).next).hp : -4;
        seeker.peek = world.Has<Health>(seeker.target) ? Peek(world.Get<Health>(seeker.target), 2) : -5;
    }

    // What may be missing where nothing takes it at once is a local of its own first; arithmetic on it is the test
    // of each part, then the sum
    [Simulate]
    static void Works(ref Seeker seeker, World world)
    {
        int? hp = null;
        if (world.Has<Health>(seeker.target)) hp = world.Get<Health>(seeker.target).hp;
        seeker.half = Half(hp);
        int? kept = null;
        if (world.Has<Health>(seeker.target)) kept = world.Get<Health>(seeker.target).hp + 1;
        seeker.halfSum = Half(kept);
        seeker.lifted = world.Has<Health>(seeker.target) ? world.Get<Health>(seeker.target).hp + 1 : -9;
        seeker.liftedBoth = world.Has<Health>(seeker.target) && world.Has<Health>(seeker.spare) ? world.Get<Health>(seeker.target).hp + world.Get<Health>(seeker.spare).hp * 2 : -10;
        seeker.minus = world.Has<Health>(seeker.target) ? -world.Get<Health>(seeker.target).hp : -13;
        seeker.liftedAbove = world.Has<Health>(seeker.target) && seeker.best != null && world.Get<Health>(seeker.target).hp * 2 > seeker.best.Value;
        seeker.liftedNull = !(world.Has<Health>(seeker.target) && seeker.best != null);
        if (seeker.best != null) seeker.keptSum = seeker.best.Value + 1;
        else seeker.keptSum = null;
        int? hp2 = null;
        if (world.Has<Health>(seeker.target)) hp2 = world.Get<Health>(seeker.target).hp;
        if (hp2 is int found) seeker.found = found;
        else seeker.found = -11;
        seeker.chained = world.Has<Health>(seeker.target) && world.Has<Health>(world.Get<Health>(seeker.target).next) ? Peek(world.Get<Health>(world.Get<Health>(seeker.target).next), 1) : -12;
        if (world.Has<Health>(seeker.target) && world.Has<Health>(world.Get<Health>(seeker.target).next)) seeker.keptDeep = world.Get<Health>(world.Get<Health>(seeker.target).next).hp;
        else seeker.keptDeep = null;
    }

    // The Edit's own skip is both tests: a reference read through one that names nothing is no entity
    [Simulate]
    static void Pokes(in Seeker seeker, ref World world)
    {
        world.Edit(world.Get<Health>(seeker.target).next, (ref Health next) => Poke(ref next, 1)); // expect: PCS0938
    }

    static void Breed() => Spawn(new Token());

    [Simulate]
    static void Breeds(in Seeker seeker, World world)
    {
        if (seeker.age == 1 || seeker.age == 8)
        {
            if (world.Has<Health>(seeker.target) && world.Has<Health>(world.Get<Health>(seeker.target).next)) Breed();
        }
    }

    [Simulate]
    static void Picks(ref Seeker seeker, World world)
    {
        seeker.either = world.Has<Health>(seeker.target) ? seeker.target : seeker.spare;
    }

    [Simulate]
    static void Names(ref Seeker seeker, World world, Entity entity)
    {
        seeker.named = world.Has<Health>(seeker.target) ? seeker.target : entity;
    }

    [Simulate]
    static void Keeps(ref Seeker seeker, World world)
    {
        if (world.Has<Health>(seeker.target)) seeker.kept = world.Get<Health>(seeker.target).hp;
        else seeker.kept = null;
        if (seeker.age > 1)
        {
            if (world.Has<Health>(seeker.target)) seeker.late = world.Get<Health>(seeker.target).hp;
            else seeker.late = null;
        }
        int? h = null;
        if (world.Has<Health>(seeker.target)) h = world.Get<Health>(seeker.target).hp;
        if (h is int v) seeker.fromLocal = v;
        else seeker.fromLocal = -2;
        seeker.asked = Ask(seeker, world) ?? -3;
        seeker.told = Tell(seeker, world) ?? -3;
        var following = world.Has<Health>(seeker.target) ? world.Get<Health>(seeker.target).next : default;
        seeker.nextThere = world.Has<Health>(following);
        Vector3? p = null;
        if (world.Has<Health>(seeker.target)) p = world.Get<Transform>(seeker.target).localPosition;
        seeker.py = p != null ? p.Value.y : -1f;
    }

    static int? Ask(in Seeker seeker, World world)
    {
        if (world.Has<Health>(seeker.target)) return world.Get<Health>(seeker.target).hp;
        return null;
    }

    static int? Tell(in Seeker seeker, World world)
    {
        if (seeker.age > 100) return null;
        if (world.Has<Health>(seeker.target)) return world.Get<Health>(seeker.target).hp;
        return null;
    }

    [Simulate]
    static void Strike(in Seeker seeker, ref World world)
    {
        if (seeker.age == 2) world.Edit(seeker.target, (ref Health target) => Hurt(ref target, 1)); // expect: PCS0938
        if (seeker.age == 9) Hit(seeker, ref world);
    }

    static void Hit(in Seeker seeker, ref World world) => world.Edit(seeker.spare, (ref Health spare) => Hurt(ref spare, 2)); // expect: PCS0938

    static void Refill(ref Seeker seeker, World world)
    {
        if (!world.Has<Health>(seeker.target)) seeker.target = seeker.spare;
    }

    // A `T?` is the same C# here as in an identity: these lines are ../identity-nulls' own
    [Simulate]
    static void Values(ref Seeker seeker)
    {
        seeker.flags = 0;
        if (seeker.best == null) seeker.flags += 1;
        if (seeker.best != null) seeker.flags += 2;
        if (seeker.best > 2) seeker.flags += 4;
        if (seeker.best == 2) seeker.flags += 8;
        if (seeker.best != seeker.worst) seeker.flags += 16;
        if (seeker.best == seeker.worst) seeker.flags += 32;
        if (3 < seeker.best) seeker.flags += 64;
        if (seeker.best <= seeker.worst) seeker.flags += 128;
        seeker.given = seeker.best.GetValueOrDefault(7);
        if (seeker.age == 2) seeker.best = 2;
        if (seeker.age == 3) seeker.best ??= 5;
        if (seeker.age == 4) seeker.worst ??= 5;
        if (seeker.age == 5) seeker.best = seeker.age > 9 ? seeker.age : null;
        if (seeker.age == 6) seeker.best = seeker.age > 9 ? null : (int?)seeker.age;
    }

    [Simulate]
    static void Aims(ref Seeker seeker)
    {
        seeker.aimed = seeker.aim != null;
        seeker.ax = seeker.aim?.x ?? -1f;
        seeker.far = seeker.aim?.sqrMagnitude ?? -1f;
        seeker.length = seeker.aim?.magnitude ?? -1f;
        seeker.sum = seeker.pair?.Sum ?? -1;
        if (seeker.age == 2)
        {
            seeker.aim = new Vector3(3f, 4f, 5f);
            seeker.pair = new Pair { a = 1, b = 2 };
        }
        if (seeker.age == 4)
        {
            seeker.aim = null;
            seeker.pair = null;
        }
    }

    [Simulate]
    static void Owns(ref Seeker seeker, World world, Entity entity)
    {
        var hasMine = world.TryGet<Health>(entity, out var mine);
        seeker.own = hasMine ? mine.hp : -6;
        seeker.ownAbove = hasMine && mine.hp > 6;
        seeker.ownInline = world.Has<Health>(entity) ? world.Get<Health>(entity).hp : -7;
    }

    [Simulate]
    static void Finds(ref Seeker seeker, Query<HealthRow> everyHealth)
    {
        seeker.total = 0;
        foreach (var found in everyHealth)
            seeker.total += found.health.hp;
    }

    [Simulate]
    static void Fill(ref Seeker seeker, World world)
    {
        if (seeker.age == 5 && !world.Has<Health>(seeker.spare)) seeker.spare = seeker.target;
        if (seeker.age == 6) Refill(ref seeker, world);
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var spare = Spawn(new Health { hp = 9 }, new Transform());
        var prey = Spawn(new Health { hp = 4, mortal = true, next = spare }, new Transform());
        Spawn(new Seeker { target = prey, spare = spare });
        Spawn(new Seeker(), new Health { hp = 7 }, new Transform());
    }
}
