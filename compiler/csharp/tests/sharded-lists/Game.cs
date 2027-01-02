// A world split between servers has a copy of an entity on each that sees it, and its lists and its data go with it: they
// are the entity's own values there, as nothing says which server an object two of them named would be of.

using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Sharded lists", shards = true, reach = 8f)]

public struct Main : IScene { }

public class Item { public int count; }

public struct Bag : IComponent
{
    public List<int> nums;
    public List<Item> items;
    public Item held;
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Bag { nums = new List<int>(), items = new List<Item>(), held = new Item() });

    [Simulate]
    static void Fill(ref Bag bag)
    {
        bag.nums.Add(bag.nums.Count);
        foreach (var n in bag.nums) bag.held.count += n;
        if (bag.items.Count < 4) bag.items.Add(new Item { count = bag.held.count });
        foreach (var item in bag.items) item.count += 1;
        bag.items[0].count -= bag.held.count;
    }
}
