using System.Linq;
using PurrNet.Cheetah;

// Reads the Inventory's properties through a reference: each is the Inventory's field, read through the World
public class Shopper : SimulatedIdentity
{
    public Inventory inventory;
    public int seen;
    public int total;
    public int priced;
    public int kinds;
    public int last;
    public int bar;

    [Simulate]
    void Browse()
    {
        if (inventory == null)
            return;
        seen = inventory.Slots.Count;
        total = inventory.Every.Sum(s => s.count);
        priced = 0;
        foreach (var price in inventory.Prices)
            priced += price.Value;
        kinds = inventory.Kinds.Count;
        last = inventory.Slots.Count > 0 ? inventory.Slots[inventory.Slots.Count - 1].item : 0;
        bar = inventory.Hotbar.Count + (inventory.Kinds.Contains(0) ? 10 : 0);
    }
}
