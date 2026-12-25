using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Item
{
    public int id;
    public int count;
    public int owner;
}

// An inventory with its own methods: each is handed an item and keeps it
[Serializable]
public class Bag
{
    public List<Item> items = new List<Item>();
    public Item held = new Item();
    public Item[] places = { new Item(), new Item(), new Item(), new Item() };
    public int refused;

    public void Take(Item item) { items.Add(item); }

    // Changed before it is kept, and after
    public void Own(Item item, int owner)
    {
        item.owner = owner;
        items.Add(item);
        item.count++;
    }

    public void Mark(Item item, int owner)
    {
        item.owner = owner;
        Take(item);
    }

    public bool Try(Item item, int max)
    {
        if (item == null) return false;
        if (items.Count >= max) { refused++; return false; }
        items.Add(item);
        return true;
    }

    // One place or another
    public void Hold(Item item)
    {
        if (item.id > 3) held = item;
        else items.Add(item);
    }

    // The first free place
    public bool Fill(Item item)
    {
        for (int i = 0; i < places.Length; i++)
        {
            if (places[i].id != 0) continue;
            places[i] = item;
            return true;
        }
        return false;
    }

    public int Sum()
    {
        int sum = held.id * 5 + held.count + refused;
        foreach (var item in items) sum = (sum * 7 + item.id * 3 + item.count + item.owner) % 100003;
        foreach (var item in places) sum = (sum * 7 + item.id + item.count) % 100003;
        return sum;
    }
}

public class Bags : SimulatedIdentity
{
    Bag bag = new Bag();
    Bag other = new Bag();
    List<Item> ground = new List<Item>();
    List<Item> loot = new List<Item>();
    Queue<Item> line = new Queue<Item>();
    public int ticks;
    public int state;
    public int last;
    public int tried;
    public int sum;
    public int rest;

    int Roll(int below)
    {
        state = (state * 1103 + 12345) % 65536;
        return state / 7 % below;
    }

    void Give(Item item) => bag.Take(item);

    void Lay(Item item)
    {
        if (item is null) return;
        ground.Add(item);
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        Lay(new Item { id = 1 + Roll(6), count = Roll(4) });
        bag.Take(new Item { id = 1 + Roll(6) });
        bag.Own(new Item { id = 1 + Roll(6) }, Roll(3));
        other.Own(new() { id = 1 + Roll(6) }, 4);

        var made = new Item { id = 1 + Roll(6) };
        made.count = Roll(5);
        bag.Mark(made, 2);

        var kept = new Item { id = 1 + Roll(6) };
        bag.Take(kept);
        last = kept.id;

        if (bag.Try(new Item { id = 2 }, 6)) tried++;
        bag.Hold(new Item { id = 1 + Roll(6), count = 3 });
        if (!other.Fill(new Item { id = 1 + Roll(3), count = ticks % 5 })) other.places[Roll(4)].id = 0;

        // Taken out of where it is, then handed on; or handed on, then taken out
        var first = ground[0];
        ground.RemoveAt(0);
        Give(first);
        var second = bag.items[Roll(bag.items.Count)];
        other.Take(second);
        bag.items.Remove(second);
        var third = bag.items.Find(i => i.id == 2);
        if (third != null) { loot.Add(third); bag.items.Remove(third); }

        if (Roll(3) == 0) line.Enqueue(new Item { id = 9, count = ticks });
        if (line.TryDequeue(out var next)) Lay(next);

        if (loot.Count > 2)
        {
            foreach (var item in loot)
            {
                if (item.id == 5) continue;
                other.Mark(item, 7);
            }
            loot.Clear();
        }

        if (bag.items.Count > 8) bag.items.RemoveRange(0, 5);
        if (other.items.Count > 8) other.items.RemoveRange(1, 6);
        foreach (var item in bag.items) if (item.id == 4) item.count++;
        sum = bag.Sum();
        rest = other.Sum() + ground.Count + loot.Count;
    }
}
