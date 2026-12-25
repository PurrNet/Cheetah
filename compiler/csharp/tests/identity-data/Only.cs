// Methods whose only change goes through a name for a place: the study, which reads a method before any of it is
// written, has to see that the change is of the entity's own list (the component is handed `mut`).

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A struct that holds one: a list gives a struct as a copy in C#, and the `Slot` in the copy is still the one object
public struct Pocket
{
    public Slot slot;
    public int n;
}

public class Only : SimulatedIdentity
{
    public List<Slot> slots = new List<Slot>();
    public List<Pocket> pockets = new List<Pocket>();
    public List<Slot> spare = new List<Slot>();

    [Simulate]
    void Each()
    {
        foreach (Slot each in slots)
            each.count++;
    }

    [Simulate]
    void Named()
    {
        if (slots.Count == 0)
            return;
        Slot first = slots[0];
        first.Take(1);
    }

    [Simulate]
    void Handed()
    {
        if (slots.Count == 0)
            return;
        Slot first = slots[0];
        Inventory.Refill(first, 1);
    }

    // What is changed through the class in a struct's copy is changed for the list too: its number where it is, and
    // its text with the struct taken out and put back
    [Simulate]
    void Pocketed()
    {
        if (pockets.Count == 0)
            return;
        pockets[0].slot.count += 3;
        pockets[0].slot.name = "pocket";
    }

    // A method that hands what it is handed on to one that changes it changes its caller's too
    [Simulate]
    void Passed()
    {
        if (slots.Count == 0)
            return;
        Slot first = slots[0];
        Pass(first);
    }

    static void Pass(Slot slot)
    {
        Inventory.Refill(slot, 2);
    }

    // An Add at the end of a list moves none of its elements: the name stands for the first all along
    [Simulate]
    void Grown()
    {
        if (spare.Count == 0 || spare.Count >= 3)
            return;
        Slot first = spare[0];
        first.count++;
        spare.Add(new Slot { count = 50 });
        first.count += 10;
    }
}
