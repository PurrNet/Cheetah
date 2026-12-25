// The twin of ../identity-getters in static methods, whose schedule must be this one's. Each line that reads a
// property there is written here with the property's code in the method itself: the two schedules being the same
// says a `get` that is a function reaches no more than its line written in the method would. One place is not
// written so, `Survey`: a query's row handed to a function is read whole,
// where the same line in the loop reads the one field, so the twin hands its row to a
// function too. With `world.Has<Enemy>(row.tower.target)` in the loop the two schedules differ, in what `Survey`
// waits for.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Getters", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public struct Enemy : IComponent
{
    [Default(3)] public int worth;
    public int age;
    public bool mortal;
}

public struct Health : IComponent
{
    [Default(5)] public int hp;
}

public struct Tower : IComponent
{
    public Entity target;
    public Entity partner;
    public int shots;
    [Default(0.15f)] public float cool;

    public int has, dead, cooled, twice, level, can, sum, me, weighed, guard, armed;
    public int partnerHas, partnerLevel, maybe, partnerGuard, bare;
    public float place;
    [Local] public float glow;
}

public struct TowerRow : IRow
{
    public Tower tower;
}

public static class Getters
{
    [Simulate]
    static void Tick(ref Enemy enemy, Entity entity)
    {
        enemy.age += 1;
        if (enemy.mortal && enemy.age == 3) entity.Destroy();
    }

    [Simulate]
    static void Wear(ref Health health) => health.hp -= 1;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var enemy = Spawn(new Enemy { mortal = true });
        var first = Spawn(new Tower { target = enemy }, new Health(), new Transform { localPosition = new float3(2, 3, 0) });
        Spawn(new Tower { partner = first }, new Health { hp = 2 }, new Transform { localPosition = new float3(1, 1, 0) });
    }

    [Simulate]
    static void Look(in Transform transform, ref Tower tower, in Health health, in Time time, World world)
    {
        tower.has = world.Has<Enemy>(tower.target) ? 1 : 0;
        tower.place = transform.localPosition.x + transform.position.y;
        tower.dead = health.hp <= 0 ? 1 : 0;
        tower.cooled = time.t >= tower.cool ? 1 : 0;
    }

    [Simulate]
    static void Count(ref Tower tower, in Health health, in Time time, World world, Entity entity)
    {
        tower.twice = tower.shots * 2;
        tower.level = tower.shots > 2 ? 2 : world.Has<Enemy>(tower.target) ? 1 : 0;
        tower.can = world.Has<Enemy>(tower.target) && time.t >= tower.cool && !(health.hp <= 0) ? 1 : 0;
        if (world.Has<Enemy>(tower.target) && time.t >= tower.cool && !(health.hp <= 0)) tower.shots += 1;
        tower.sum = (world.Has<Enemy>(tower.target) ? world.Get<Enemy>(tower.target).worth : -1) + tower.shots * 2;
        var self = entity;
        tower.me = self == entity ? 1 : 0;
        tower.weighed = tower.shots + 1;
        tower.guard = world.Has<Health>(entity) ? world.Get<Health>(entity).hp : -1;
    }

    [Simulate]
    static void Ask(ref Tower tower, World world)
    {
        tower.partnerHas = world.Has<Tower>(tower.partner) && world.Has<Enemy>(world.Get<Tower>(tower.partner).target) ? 1 : 0;
        tower.partnerLevel = !world.Has<Tower>(tower.partner) ? -1
            : world.Get<Tower>(tower.partner).shots > 2 ? 2 : world.Has<Enemy>(world.Get<Tower>(tower.partner).target) ? 1 : 0;
        tower.maybe = !world.Has<Tower>(tower.partner) ? -2
            : world.Has<Enemy>(world.Get<Tower>(tower.partner).target) ? world.Get<Enemy>(world.Get<Tower>(tower.partner).target).worth : -1;
        tower.partnerGuard = !world.Has<Tower>(tower.partner) ? -3
            : world.Has<Health>(tower.partner) ? world.Get<Health>(tower.partner).hp : -1;
        tower.bare = world.Get<Tower>(tower.partner).shots > 2 ? 2 : world.Has<Enemy>(world.Get<Tower>(tower.partner).target) ? 1 : 0; // expect: PCS0938
    }

    [Simulate]
    static void Survey(ref Tower tower, Query<TowerRow> everyTower, World world)
    {
        int found = 0;
        foreach (var row in everyTower)
            if (HasTarget(row.tower, world)) found += 1;
        tower.armed = found;
    }

    static bool HasTarget(in Tower tower, World world) => world.Has<Enemy>(tower.target);

    [View, Native]
    static void Show(ref Tower tower, World world)
    {
        tower.glow = tower.shots * 2 + (world.Has<Tower>(tower.partner) ? world.Get<Tower>(tower.partner).shots * 2 : 0) + (tower.glow > 0f ? 1f : 0f);
    }
}
