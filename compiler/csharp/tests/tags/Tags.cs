// The game of ../identity-tags-note written by hand in static methods: its twin, whose schedule must be this one's.
// What Unity calls a tag is a component with nothing in it here, as a person would write it: asking for the tag is
// `Has`, giving it takes the others off and adds the one, and a search of the scene is a query. Each system has the
// name the identity's method lowers to and each tag's component the name the lowering gives it, so the two schedules
// are compared as they are.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;
using Tag = UnityEngine.Tags;

[assembly: Settings(title = "Tags", tickRate = 30, maxPlayers = 2)]

// The four tags the game names. The one its code gives an entity is kept in the entity's row ([Sparse]): it is given
// to whatever entity the code is handed, and as a component that moves its entity it would double the combinations
// the game is compiled for
namespace UnityEngine.Tags
{
    public struct Boss : IComponent { }
    [Sparse] public struct Dead : IComponent { }
    public struct Enemy : IComponent { }
    public struct Player : IComponent { }
}

public struct Main : IScene { }

public struct Totals : ISingleton
{
    public int enemies;
    public int turrets;
    public int anyHealth;
}

public struct Enemy : IComponent
{
    [Default(3)] public int health;
    public int bossTicks;
}

public struct Turret : IComponent
{
    public Entity player;
    public Entity weakest;
    public int near;
    public int wave;
    [Default(5f)] public float range;
}

public struct Any : IRow { public Entity entity; }

public struct EnemyRow : IRow
{
    public Entity entity;
    public Enemy enemy;
}

public static class Tags
{
    [Simulate]
    static void Enemy_Update(Entity entity, ref Enemy enemy, World world)
    {
        if (world.Has<Tag.Boss>(entity)) enemy.bossTicks++;
        if (enemy.health > 0) enemy.health--;
        else if (!world.Has<Tag.Dead>(entity)) SetDead(entity);
    }

    // An object has one tag: the others are taken off
    static void SetDead(Entity entity)
    {
        entity.Remove<Tag.Boss>();
        entity.Remove<Tag.Enemy>();
        entity.Remove<Tag.Player>();
        entity.Add(new Tag.Dead());
    }

    [Simulate]
    static void Count(ref Totals totals, [With<Tag.Enemy>] Query<Any> everyTaggedEnemy, [With<Turret>] Query<Any> everyTurret, [With<Enemy>] Query<Any> everyEnemy, World world)
    {
        int tagged = 0;
        foreach (var row in everyTaggedEnemy) tagged += 1;
        totals.enemies = tagged;
        int turrets = 0;
        foreach (var row in everyTurret) turrets += 1;
        totals.turrets = turrets;
        Entity any = default;
        foreach (var row in everyEnemy)
        {
            any = row.entity;
            break;
        }
        totals.anyHealth = world.Has<Enemy>(any) ? world.Get<Enemy>(any).health : 0;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Enemy(), new Transform { localPosition = new float3(1, 0, 0) });
        Spawn(new Enemy { health = 1 }, new Transform { localPosition = new float3(9, 0, 0) });
        Spawn(new Turret(), new Transform());
    }

    // A handler that waits: what `[On<Events.Spawned>] IEnumerator Start()` is. Each time it goes on it asks its query again
    [On<Events.Spawned>]
    static async PurrTask Turret_Start(Events.Spawned spawned, Turret turret, [With<Tag.Player>] Query<Any> everyTaggedPlayer, [With<Tag.Enemy>] Query<Any> everyTaggedEnemy)
    {
        Entity found = default;
        foreach (var row in everyTaggedPlayer)
        {
            found = row.entity;
            break;
        }
        if (found != default) turret.player = found;
        while (true)
        {
            turret.wave++;
            await Wait.Seconds(1f);
            while (FirstOfTaggedEnemy(everyTaggedEnemy) != default) await Wait.Ticks(1);
        }
    }

    [Simulate]
    static void Turret_Update(in Transform transform, ref Turret turret, Query<EnemyRow> everyEnemy, [With<Tag.Enemy>] Query<Any> everyTaggedEnemy, World world)
    {
        turret.near = 0;
        foreach (var tagged in everyTaggedEnemy)
        {
            if (Math.Distance(transform.position, world.LocalToWorld(tagged.entity).c3.xyz) < turret.range) turret.near++;
        }
        turret.weakest = default;
        foreach (var enemy in everyEnemy)
        {
            if (!world.Has<Enemy>(turret.weakest) || enemy.enemy.health < world.Get<Enemy>(turret.weakest).health) turret.weakest = enemy.entity;
        }
    }

    // The first of a query's entities, in the order the simulation keeps them: none where it has none. With a `break`
    // and no `return` in the loop, which is the form whose steps go at once where a system that runs once a tick
    // hands the query; and under the name the lowering gives its own, so that the two schedules name one function
    static Entity FirstOfTaggedEnemy([With<Tag.Enemy>] Query<Any> rows)
    {
        Entity found = default;
        foreach (var row in rows)
        {
            found = row.entity;
            break;
        }
        return found;
    }
}
