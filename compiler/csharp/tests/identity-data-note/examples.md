# The game's own data classes

The comment above a method is the Purr it lowers to: its system's or handler's parameters, the name aside, and
after a colon what purrc says of its threads; a comment at a line's end is what that line becomes. Each class is
a file under `using PurrNet.Cheetah; using UnityEngine; using static PurrNet.Cheetah.Match;`; what they name
and don't show is the test's `Support.cs`.

```csharp
using System;
using System.Collections.Generic;

[Serializable]
public class Wave
{
    public int count;
    public float rate = 1f;                       // an initializer is the value's default
    public string title = "wave";
}

public class WaveSpawner : SimulatedIdentity
{
    public List<Wave> waves = new List<Wave>();   // List<Wave> waves = [];
    public Wave current;                          // a second place that holds one: nothing changes a Wave
    public int index;
    public int sent;
    public float wait;

    // system (mut WaveSpawner waveSpawner): across threads
    [Simulate]
    public void OnTick()
    {
        if (index >= waves.Count) return;
        Wave wave = waves[index];                 // Wave wave = waveSpawner.waves[waveSpawner.index];
        sent += wave.count;
        wait = wave.count / wave.rate;
        current = wave;                           // waveSpawner.current = wave;
        index++;
    }
}
```

```csharp
using System;
using System.Collections.Generic;

[Serializable]
public class Slot
{
    public int count;
    public string item = "";

    public void Take(int amount) => count -= amount;   // mut void Take(int amount)
}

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
```
