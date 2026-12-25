// Interfaces on simulated classes in static methods: the twin of ../identity-interfaces, whose schedule must be this
// one's and whose run ends with this one's world hash (compiler/tests/e2e/identity_interfaces_test.c). Each class is a
// component here, a value of an interface is an Entity, and what a call through the interface runs is picked by hand:
// a test of which component the entity has, the Harvester before the Unit it is.

using System.Collections.Generic;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Interfaces", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent
{
    [Default(10)] public int hp;
    public int dents;
    [Default(2)] public int Armor;
}

public struct Gunner : IComponent
{
    public Entity target;
    public Entity other;
    public Entity none;
    public Entity tool;
    public Entity ally;
    public Entity box;
    public List<Entity> all;
    public int ticks;
    public int sum;
    public int weighed;
    public int used;
    public int kinds;
    public int armors;
    public int found;
}

public struct Harvester : IComponent { public int carried; }

public struct Lever : IComponent { public int pulls; }

public struct Unit : IComponent
{
    [Default(10)] public int health;
    public int hits;
}

// Named as the twin's: the entities Setup makes are named by it, `Rules_Setup`, so the two worlds hash the same
public static class Rules
{
    [Simulate, With<Unit>]
    static void Gunner_Tick(ref Gunner gunner, ref World world, Entity entity)
    {
        gunner.ticks++;
        if (gunner.all.Count == 0)
        {
            gunner.all.Add(gunner.target);
            gunner.all.Add(gunner.other);
            gunner.all.Add(gunner.ally);
            gunner.all.Add(entity);
        }
        if (IsDamageable(gunner.target, world)) TakeDamage(gunner.target, ref world, 1, entity);
        if (IsDamageable(gunner.none, world)) TakeDamage(gunner.none, ref world, 5, entity);
        Hit(ref world, entity, gunner.other, 3);
        Hit(ref world, entity, gunner.none, 9);
        gunner.sum = 0;
        foreach (var d in gunner.all)
        {
            gunner.sum += Health(d, world); // expect: PCS0938
            gunner.armors += Armor(d, world);
        }
        gunner.weighed = Weigh(world, gunner.target, 2) + Weigh(world, gunner.none, 7);
        gunner.used += Use(gunner.tool, ref world, 1); // expect: PCS0938
        if (world.Has<Harvester>(gunner.other)) gunner.kinds += world.Get<Harvester>(gunner.other).carried + 10;
        if (world.Has<Crate>(gunner.target)) gunner.kinds += 100;
        if (world.Has<Crate>(gunner.box)) gunner.armors += Armor(gunner.box, world);
        if (IsDamageable(gunner.none, world)) gunner.found += 100000;
        Entity asked = gunner.box;
        if (IsUsable(asked, world)) gunner.used += Use(asked, ref world, 2);
        if (IsDamageable(gunner.box, world)) gunner.found += Armor(gunner.box, world);
        if (IsUsable(gunner.ally, world)) gunner.found += 1000;
        Entity usable = gunner.other;
        if (!IsUsable(usable, world)) gunner.found += 10;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var crate = Spawn(new Crate { hp = 50 });
        var unit = Spawn(new Unit { health = 30 });
        var harvester = Spawn(new Harvester { carried = 3 }, new Unit { health = 20 });
        var lever = Spawn(new Lever());
        Spawn(new Gunner { target = crate, other = harvester, tool = lever, ally = unit, box = crate }, new Unit { health = 40 });
    }

    static void Hit(ref World world, Entity self, Entity d, int amount)
    {
        if (IsDamageable(d, world)) TakeDamage(d, ref world, amount, self);
    }

    static int Weigh(World world, Entity d, int by) => IsDamageable(d, world) ? Health(d, world) * by : 0;

    // What a call through an interface picks by hand: the entity's class's
    static bool IsDamageable(Entity self, World world) => world.Has<Crate>(self) || world.Has<Unit>(self);

    static bool IsUsable(Entity self, World world) => world.Has<Crate>(self) || world.Has<Lever>(self);

    static void TakeDamage(Entity self, ref World world, int amount, Entity from)
    {
        if (world.Has<Crate>(self))
        {
            int dents = world.Get<Unit>(from).health > 35 ? 2 : 1;
            world.Edit(self, (ref Crate crate) =>
            {
                crate.hp -= amount;
                crate.dents += dents;
            });
            return;
        }
        if (world.Has<Harvester>(self))
        {
            world.Edit(self, (ref Unit unit) =>
            {
                unit.health -= amount - 1;
                unit.hits++;
            });
            world.Edit(self, (ref Harvester harvester) => harvester.carried = 0);
            return;
        }
        world.Edit(self, (ref Unit unit) =>
        {
            unit.health -= amount;
            unit.hits++;
        });
    }

    static int Use(Entity self, ref World world, int times)
    {
        if (world.Has<Crate>(self)) return times * 2;
        int pulls = world.Get<Lever>(self).pulls + times;
        world.Edit(self, (ref Lever lever) => lever.pulls = pulls);
        return pulls;
    }

    static int Health(Entity self, World world)
    {
        if (world.Has<Crate>(self)) return world.Get<Crate>(self).hp;
        return world.Get<Unit>(self).health;
    }

    static int Armor(Entity self, World world)
    {
        if (world.Has<Crate>(self)) return world.Get<Crate>(self).Armor;
        if (world.Has<Harvester>(self)) return 1;
        return 0;
    }
}
