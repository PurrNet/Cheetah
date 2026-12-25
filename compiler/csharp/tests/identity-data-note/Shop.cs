using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

public class Shop : SimulatedIdentity
{
    public Inventory customer;
    public int sold;

    // system (mut Shop shop, mut World world): on one thread, an Edit of a class that holds a list
    [Simulate]
    void Sell()
    {
        if (customer == null) return;
        Slot first = customer.slots[0];           // a name for the customer's element
        Fill(first, "potion");                    // an Edit of the customer: the element out, Fill, the element back // expect: PCS0905
        sold++;
    }

    static void Fill(Slot slot, string item)      // void Fill(mut Slot slot, string item): it changes the one it is handed
    {
        slot.item = item;
        slot.count++;
    }
}
