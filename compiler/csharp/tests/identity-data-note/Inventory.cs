using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Inventory : SimulatedIdentity
{
    public List<Slot> slots = new List<Slot>();
    public int selected;
    public int used;

    // system (mut Inventory inventory): across threads
    [Simulate]
    public void OnTick()
    {
        if (slots.Count == 0) return;
        Slot slot = slots[selected];              // no line: `slot` is the element, wherever it is read
        slot.count--;                             // inventory.slots[inventory.selected].count--;
        if (slot.count <= 0) slot.item = "";      // the element out of its list, its text set, the element back
        foreach (Slot each in slots)              // for (int eachAt = 0; eachAt < inventory.slots.count; eachAt++)
            each.Take(1);                         //     the element out, each.Take(1), the element back
        foreach (Slot each in slots)              // nothing in this loop changes one: a loop over what the list holds
            used += each.count;
        selected = (selected + 1) % slots.Count;
    }
}
