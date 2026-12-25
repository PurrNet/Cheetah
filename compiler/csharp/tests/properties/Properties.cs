// The twin of ../identity-properties in static methods, whose schedule must be this one's: a component's properties
// with code are what an identity's lower to, read and set through the component a method is handed, through the
// World for another entity's.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Properties", tickRate = 10, maxPlayers = 1)]

public enum Mood { Calm, Angry }

public struct Pair
{
    public int a, b;

    public int Sum => a + b;
}

public struct Tally : ISingleton
{
    public int dead, seen;
}

public struct Main : IScene { }

public struct Health : IComponent
{
    [Default(5)] public int hp;
    [Default(10)] public int max;
    public Mood mood;
    public Pair pair;
    [Default(3)] public int hearts;
    [Default(3)] public int maxHearts;
    public int age;

    public bool IsDead => hp <= 0;

    public bool Alive => !IsDead && this.hp > 0;

    public float Normalized => (float)hp / Full;

    public int Full => max;

    public bool Angry { get { return mood != Mood.Calm; } }

    public int Hearts
    {
        get { return hearts; }
        set { hearts = Mathf.Clamp(value, 0, maxHearts); }
    }

    public int Doubled
    {
        get
        {
            int twice = Properties.Twice(hp);
            if (twice > max) return max;
            return twice + pair.Sum;
        }
        set => hp = value / 2;
    }
}

public struct Hunter : IComponent
{
    public Entity target;
    public int age;
    public int seenDead;
    public bool ownAlive;
    [Local] public float shown;
}

public struct HealthRow : IRow
{
    public Health health;
}

public static class Properties
{
    public static int Twice(int n) => n * 2;

    [Simulate]
    static void Live(ref Health health)
    {
        health.age += 1;
        if (health.IsDead) return;
        if (health.age == 2) health.Hearts -= 1;
        if (health.age == 3) health.Hearts++;
        if (health.age == 4) health.Hearts = 9;
        if (health.age == 5 && health.Normalized >= 0.5f && health.Alive && !health.Angry) health.Doubled = 6;
        if (health.age == 6) health.hp = health.Doubled;
        if (health.age == 7) health.Hearts = -4;
        if (health.age == 10)
        {
            health.hp = 8;
            health.hp = health.Doubled;
        }
        if (Weak(health)) health.mood = Mood.Angry;
    }

    static bool Weak(in Health health) => health.Normalized < 0.25f && health.Alive;

    [Simulate]
    static void Hunt(ref Hunter hunter, in Health health, ref World world)
    {
        hunter.age += 1;
        hunter.ownAlive = health.Alive;
        if (!world.Has<Health>(hunter.target)) return;
        if (world.Get<Health>(hunter.target).IsDead)
        {
            hunter.seenDead += 1;
            return;
        }
        // C# keeps a `ref` parameter out of a lambda: what the block takes of the hunter is a local first
        int age = hunter.age;
        world.Edit(hunter.target, (ref Health target) =>
        {
            if (age == 2) target.Doubled = 2;
            if (age == 4) target.Doubled += 4;
            if (age == 8) target.hp = 0;
        });
    }

    [Simulate, With<Hunter>]
    static void Count(ref Tally tally, Query<HealthRow> everyHealth)
    {
        tally.dead = 0;
        foreach (var row in everyHealth)
        {
            tally.seen += 1;
            if (row.health.IsDead) tally.dead += 1;
        }
    }

    [View, Native]
    static void Show(ref Hunter hunter, World world)
    {
        if (world.Has<Health>(hunter.target)) hunter.shown = world.Get<Health>(hunter.target).Normalized;
    }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var prey = Spawn(new Health { hp = 4, pair = new Pair { a = 1, b = 2 } });
        Spawn(new Hunter { target = prey }, new Health());
    }
}
