// A list in a struct handed out by `out`, changed where the struct is never written back: C# would have changed the place's

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Hero : IComponent { public int Xp; public List<int> Taken; }

[With<Hero>]
public struct HeroId : IRow { public Entity entity; }

public struct Bag { public int[] Slots; }

public struct Bags : ISingleton { public Dictionary<int, Bag> ByPlayer; }

public static class Lost
{
    [Simulate]
    static void Take(Query<HeroId> heroes, ref World world)
    {
        foreach (var row in heroes)
            if (world.TryGet<Hero>(row.entity, out var hero))
            {
                world.Set<Hero>(row.entity, hero);
                hero.Taken.Add(1); // expect: PCS0401
            }
    }

    [Simulate]
    static void Fill(ref Bags bags)
    {
        if (bags.ByPlayer.TryGetValue(1, out var bag))
            bag.Slots[0] = 4; // expect: PCS0401
    }

    static bool Made(out Bag bag)
    {
        bag = new Bag { Slots = new int[2] };
        return true;
    }

    [Simulate]
    static void Make()
    {
        if (Made(out var bag))
            bag.Slots[0]++; // expect: PCS0401
    }
}
