// The game's own data that code changes. In C# a `Slot` is an object: `Slot slot = slots[index]; slot.count += 2;`
// changes the one in the list. The simulation keeps a `Slot` as a value where it is kept, so each change is written
// as a change of that place: a local declared with an element names the element, a `foreach` that changes its
// elements goes through them by number, a method that changes the one it is handed changes the caller's, and what
// the simulation's own language changes only by replacing an element (its text, a list in it, a call of its own
// method) is the element taken out, changed and put back.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Slot
{
    public int count;
    public string name = "empty";
    public List<int> marks = new List<int>();

    public bool Empty => count == 0;

    public void Take(int amount)
    {
        count -= amount;
    }

    public bool TryTake(int amount)
    {
        if (count < amount)
            return false;
        count -= amount;
        return true;
    }
}

[Serializable]
public class Bag
{
    public int weight;
    public Slot hand = new Slot();
    public List<Slot> slots = new List<Slot>();
}

public class Inventory : SimulatedIdentity
{
    public List<Slot> slots = new List<Slot>();
    public List<Bag> bags = new List<Bag>();
    public Bag bag = new Bag();
    public Slot hand = new Slot();
    public int index;
    public int total;
    public int taken;

    [Simulate]
    void Update()
    {
        if (slots.Count == 0)
            return;
        // A number, changed where it is
        slots[0].count -= 1;
        // A local that names an element: every change through it is a change of the element
        Slot slot = slots[index];
        slot.count += 2;
        slot.name = "used";
        slot.marks.Add(total);
        slot.Take(1);
        Refill(slot, 5);
        bool ok = slot.TryTake(1);
        if (ok)
            taken++;
        if (slots[0].TryTake(2))
            taken++;
        taken += Drain(1);
        // A copy, where nothing changes one meanwhile
        Slot first = slots[0];
        total += first.count + Worth(first);
        // Every one of them
        foreach (Slot each in slots)
            each.count++;
        foreach (Slot each in slots)
            total += each.count;
        foreach (Slot each in slots)
        {
            if (each.Empty)
                each.name = "none";
        }
        // Made here, then stored
        var made = Make(3);
        made.name = "new";
        made.marks.Add(1);
        if (slots.Count < 4)
            slots.Add(made);
        // One that is no element
        hand.name = "held";
        hand.Take(1);
        Refill(hand, 2);
        bag.hand.name = "bagged";
        bag.weight += 1;
        // An element of a list in a value, and of a list in an element
        if (bag.slots.Count > 0)
        {
            bag.slots[0].name = "first";
            bag.slots[0].count += 1;
        }
        if (bags.Count > 0)
        {
            bags[0].weight += 1;
            bags[0].hand.count += 1;
            bags[0].hand.name = "theirs";
            bags[0].slots[0].count += 1;
            bags[0].slots[0].name = "deep";
            Bag held = bags[0];
            held.slots.Add(new Slot { count = 7 });
            foreach (Slot inner in held.slots)
                inner.marks.Add(2);
        }
        index = (index + 1) % slots.Count;
    }

    // What is returned is worked out with the element out of its list, and the element is back before the `return`
    int Drain(int amount)
    {
        return slots[0].TryTake(amount) ? amount : 0;
    }

    // A method that changes the one it is handed changes the caller's
    public static void Refill(Slot slot, int amount)
    {
        slot.count += amount;
        slot.name = "full";
    }

    // ...and one that only reads it is handed a value
    static int Worth(Slot slot) => slot.count * 2 + slot.name.Length;

    // One made here is the code's own until it is stored
    static Slot Make(int count)
    {
        var slot = new Slot { count = count };
        slot.marks.Add(count);
        return slot;
    }
}
