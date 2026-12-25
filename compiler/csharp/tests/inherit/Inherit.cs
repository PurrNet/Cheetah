// Classes under classes in static methods: the twin of ../identity-inherit, whose schedule must be this one's and
// whose run ends with this one's world hash (compiler/tests/e2e/identity_inherit_test.c). Each class is a component
// here, and what the classes say by deriving is written by hand: the base's system filtered `without` the classes
// that override it, a system for each of those calling the base's body as a function, a call through a reference
// that tests which class the entity is, the Spawn of a subclass with its base's component, a Chest added with its
// Crate and the Crate removed with its Chest.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Classes under classes", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public struct Aura : IComponent
{
    [Default(2)] public int radius;
    public int pulses;
}

public struct Blade : IComponent { public int swings; }

public struct Chest : IComponent { public int gold; }

public struct Crate : IComponent
{
    public int opened;
    public int knocks;
}

public struct Elite : IComponent { [Default(1)] public int rank; }

public struct Harvester : IComponent
{
    public int carried;
    public int hits;
}

public struct Knocker : IComponent
{
    public Entity box;
    public int ticks;
}

public struct Tally : IComponent
{
    public int total;
    public int harvesters;
    public int carried;
    public int plain;
}

public struct Unit : IComponent
{
    [Default(10)] public int health;
    public int ticks;
    public int state;
    public Entity target;
    public Entity gear;
    public int power;
    public int seen;
    public int cap;
    public int prior;
}

public struct Weapon : IComponent
{
    [Default(1)] public int level;
    public int timer;
    public int shots;
    public int reach;
}

public struct Knock : IEvent { public int times; }

public struct UnitRow : IRow
{
    public Entity entity;
    public Unit unit;
}

// Named as the twin's: the entities Setup makes are named by it, `Rules_Setup`, so the two worlds hash the same
public static class Rules
{
    // A Chest's Update: the Crate's, then its own
    [Simulate]
    static void Chest_Update(ref Chest chest, ref Crate crate)
    {
        Opened(ref crate);
        chest.gold += 2;
    }

    [On<Knock>]
    static void Chest_Knocked(Knock knock, ref Chest chest, ref Crate crate)
    {
        Knocked(ref crate, knock);
        chest.gold += knock.times * 10;
    }

    // A Crate's, for the Crates that aren't Chests
    [Simulate, Without<Chest>]
    static void Crate_Update(ref Crate crate) => crate.opened++;

    [On<Knock>, Without<Chest>]
    static void Crate_Knocked(Knock knock, ref Crate crate) => crate.knocks += knock.times;

    // A Harvester's Tick, for those that aren't Elites: the Unit's, reading a Harvester's MaxHealth, then its own
    // with a Harvester's Armor
    [Simulate, Without<Elite>]
    static void Harvester_Tick(ref Harvester harvester, ref Unit unit, ref World world)
    {
        UnitTick(ref unit, 80, ref world);
        harvester.carried += 1;
        if (harvester.carried > 5) unit.state = 1;
    }

    [Simulate]
    static void Elite_Tick(ref Harvester harvester, ref Unit unit, in Elite elite, ref World world)
    {
        UnitTick(ref unit, 70 + elite.rank, ref world);
        harvester.carried += 1 + elite.rank;
        if (harvester.carried > 5) unit.state = 1;
    }

    [Simulate]
    static void Knocker_Tick(ref Knocker knocker, Entity entity)
    {
        knocker.ticks++;
        knocker.box.Send(new Knock { times = knocker.ticks });
        if (knocker.ticks == 4)
        {
            entity.Add(new Chest());
            entity.Add(new Crate());
        }
        if (knocker.ticks == 8)
        {
            entity.Remove<Crate>();
            entity.Remove<Chest>();
        }
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var aura = Spawn(new Aura { radius = 3 }, new Weapon());
        var blade = Spawn(new Blade(), new Weapon { level = 2 });
        var a = Spawn(new Unit { health = 20, gear = blade });
        var h = Spawn(new Harvester { carried = 2 }, new Unit { health = 15, target = a, gear = aura });
        Spawn(new Unit { health = 30, target = h });
        var e = Spawn(new Elite { rank = 2 }, new Harvester(), new Unit { health = 40, target = h });
        Spawn(new Unit { health = 50, target = e });
        Spawn(new Tally());
        Spawn(new Crate());
        var chest = Spawn(new Chest { gold = 5 }, new Crate());
        Spawn(new Knocker { box = chest });
    }

    [Simulate]
    static void Tally_Count(ref Tally tally, Query<UnitRow> everyUnit, World world)
    {
        tally.total = 0;
        tally.harvesters = 0;
        tally.carried = 0;
        tally.plain = 0;
        foreach (var unit in everyUnit)
        {
            tally.total += unit.unit.health;
            if (world.Has<Harvester>(unit.entity)) tally.harvesters++;
            if (world.Has<Harvester>(unit.entity)) tally.carried += world.Get<Harvester>(unit.entity).carried;
            if (!world.Has<Harvester>(unit.entity)) tally.plain++;
        }
    }

    // A Unit's Tick, for the Units that aren't Harvesters
    [Simulate, Without<Harvester>]
    static void Unit_Tick(ref Unit unit, ref World world) => UnitTick(ref unit, 100, ref world);

    // A Weapon's Tick, once for each class under it with its own Range and Fire
    [Simulate]
    static void Aura_Tick(ref Weapon weapon, ref Aura aura)
    {
        weapon.reach += aura.radius;
        weapon.timer -= 1;
        if (weapon.timer <= 0)
        {
            weapon.timer = 3;
            aura.pulses += aura.radius * weapon.level;
            weapon.shots++;
        }
    }

    [Simulate]
    static void Blade_Tick(ref Weapon weapon, ref Blade blade)
    {
        weapon.reach += 1;
        weapon.timer -= 1;
        if (weapon.timer <= 0)
        {
            weapon.timer = 3;
            blade.swings++;
            weapon.level = blade.swings / 4 + 1;
            weapon.shots++;
        }
    }

    static void Opened(ref Crate crate) => crate.opened++;

    static void Knocked(ref Crate crate, Knock knock) => crate.knocks += knock.times;

    // The Unit's Tick, with the MaxHealth of the entity's class
    static void UnitTick(ref Unit unit, int cap, ref World world)
    {
        unit.ticks++;
        unit.cap = cap;
        if (world.Has<Weapon>(unit.gear)) unit.power = Power(unit.gear, world);
        var other = unit.target;
        if (world.Has<Harvester>(other) && world.Get<Harvester>(other).hits > 0) unit.seen += 10;
        if (world.Has<Harvester>(unit.target)) unit.seen += 100;
        if (world.Has<Harvester>(unit.target) && world.Get<Harvester>(unit.target).carried > 3) unit.seen++;
        if (world.Has<Unit>(unit.target) && MaxHealth(unit.target, world) < 90) unit.seen += 1000;
        if (world.HasPrevious<Unit>(unit.target)) unit.prior = PreviousMaxHealth(unit.target, world);
        if (world.Has<Unit>(unit.target) && unit.ticks % 3 == 0) TakeDamage(unit.target, ref world, 2);
    }

    // What a call through a reference picks by hand: the entity's class's body
    static int Power(Entity self, World world)
    {
        if (world.Has<Aura>(self)) return world.Get<Weapon>(self).level * world.Get<Aura>(self).radius;
        return world.Get<Weapon>(self).level;
    }

    static int MaxHealth(Entity self, World world)
    {
        if (world.Has<Elite>(self)) return 70 + world.Get<Elite>(self).rank;
        if (world.Has<Harvester>(self)) return 80;
        return 100;
    }

    static int PreviousMaxHealth(Entity self, World world)
    {
        if (world.HasPrevious<Elite>(self)) return 70 + world.GetPrevious<Elite>(self).rank;
        if (world.HasPrevious<Harvester>(self)) return 80;
        return 100;
    }

    static void TakeDamage(Entity self, ref World world, int amount)
    {
        int armor = 0;
        if (world.Has<Elite>(self)) armor = 1 + world.Get<Elite>(self).rank;
        else if (world.Has<Harvester>(self)) armor = 1;
        world.Edit(self, (ref Unit unit) =>
        {
            unit.health -= amount - armor;
            if (unit.health <= 0) unit.state = 2;
        });
        if (world.Has<Harvester>(self))
            world.Edit(self, (ref Harvester harvester) =>
            {
                harvester.hits++;
                harvester.carried = 0;
            });
    }
}
