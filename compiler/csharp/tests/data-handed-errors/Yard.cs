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

[Serializable]
public class Slot
{
    public Item item; public int at;
    public Slot() { }
    public Slot(Item item, int at) { this.item = item; this.at = at; }
}

[Serializable]
public class Bag
{
    public List<Item> items = new List<Item>();
    public Item held = new Item();
    public void Take(Item item) { items.Add(item); }
    public void Front(Item item) { items.Insert(0, item); }
    public void Own(Item item) { items.Add(item); item.count++; }
    public void Twice(Item item) { items.Add(item); held = item; } // expect: PCS0534
    public void Boost(Item item) { items[0].count++; items.Add(item); }
    public void Loop(Item item) { for (int i = 0; i < 3; i++) items.Add(item); } // expect: PCS0534
}
public class Yard : SimulatedIdentity
{
    Bag bag = new Bag();
    List<Item> ground = new List<Item>();
    List<Slot> slots = new List<Slot>();
    Queue<Item> line = new Queue<Item>();
    int n;

    void Lay(Item item) { if (item == null) return; ground.Add(item); }

    [Simulate]
    void Elsewhere() { bag.Take(ground[0]); } // expect: PCS0534

    [Simulate]
    void ChangedAfter() { var i = new Item(); bag.Take(i); i.count++; } // expect: PCS0534

    [Simulate]
    void ReadAfter() { var i = new Item(); bag.Own(i); n = i.count; } // expect: PCS0534

    [Simulate]
    void Twice() { var i = new Item(); bag.Take(i); bag.Take(i); } // expect: PCS0534

    [Simulate]
    void Moves() { var i = bag.items[2]; bag.Front(i); bag.items.RemoveAt(2); } // expect: PCS0534

    [Simulate]
    void ChangesAnother() { bag.Boost(ground[0]); ground.RemoveAt(0); } // expect: PCS0534

    [Simulate]
    void Built() { slots.Add(new Slot(ground[0], 3)); slots[0].item.count++; } // expect: PCS0534

    [Simulate]
    void Untested() { line.TryDequeue(out var q); Lay(q); } // expect: PCS0535

    [Simulate]
    void None() { Lay(null); } // expect: PCS0535

    [Simulate]
    void Left() { foreach (var i in ground) bag.Take(i); } // expect: PCS0534

    [Simulate]
    void ThenChanged() { foreach (var i in ground) { bag.Take(i); i.count++; } ground.Clear(); } // expect: PCS0534

    [Simulate]
    void Found() { var i = ground.Find(x => x.id == 3); Lay(i); } // expect: PCS0534

    [Simulate]
    void Again() { var i = new Item(); for (int k = 0; k < 3; k++) bag.Take(i); } // expect: PCS0534
}

// A part that changes what holds it
[Serializable]
public class Belt
{
    public int speed;
    public void Turn(Plant plant) { plant.made += speed; plant.belts[0].speed++; } // expect: PCS0536
}

[Serializable]
public class Plant
{
    public int made;
    public List<Belt> belts = new List<Belt>();
    public void Run() { for (int i = 0; i < belts.Count; i++) belts[i].Turn(this); } // expect: PCS0536
}
