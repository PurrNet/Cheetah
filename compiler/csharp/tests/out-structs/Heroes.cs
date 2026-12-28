// A struct handed out by `out` is a copy the code may change, whatever it holds: a list in it is the copy's too, so it's
// changed where the copy is written back after

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Hero : IComponent { public int Xp; public List<int> Taken; }

[With<Hero>]
public struct HeroId : IRow { public Entity entity; }

public struct Bag { public int Uses; public List<int> Items; }

public struct Bags : ISingleton { public int Counted; public Dictionary<int, Bag> ByPlayer; }

public static class Heroes
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Begin(Events.EarlySpawned e, ref Bags bags)
    {
        Match.Spawn(new Hero { Taken = new List<int> { 7 } });
        bags.ByPlayer[1] = new Bag { Items = new List<int> { 5 } };
    }

    [Simulate]
    static void Teach(Query<HeroId> heroes, ref World world)
    {
        foreach (var row in heroes)
            if (world.TryGet<Hero>(row.entity, out var hero))
            {
                hero.Xp += 1;
                world.Set<Hero>(row.entity, hero);
            }
    }

    [Simulate]
    static void Take(Query<HeroId> heroes, ref World world)
    {
        foreach (var row in heroes)
            if (world.TryGet<Hero>(row.entity, out var hero))
            {
                hero.Taken.Add(hero.Xp);
                hero.Taken[0] += 1;
                world.Set<Hero>(row.entity, hero);
            }
    }

    [Simulate]
    static void Swap(ref Bags bags)
    {
        if (bags.ByPlayer.TryGetValue(1, out var bag))
        {
            bag.Uses += 1;
            bag.Items = new List<int> { bag.Uses };
            bags.ByPlayer[1] = bag;
        }
    }

    // One that's only looked at and counted with, and never written back
    [Simulate]
    static void Count(ref Bags bags)
    {
        if (bags.ByPlayer.TryGetValue(1, out Bag bag))
        {
            bag.Uses += 10;
            bags.Counted = bag.Uses + bag.Items.Count;
        }
    }
}
