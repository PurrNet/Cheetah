using Godot;
using PurrNet.Cheetah;

// What simulated code can't do with a Resource
public partial class Shop : SimulatedIdentity
{
    [Export] public ItemData Item;
    public int Count;

    [Simulate]
    void Step()
    {
        Item.Price = 4; // expect: PCS0564
        Item.Price += 2; // expect: PCS0564
        Item.Steps[0] = 3; // expect: PCS0564
        Count = Item.Seen; // expect: PCS0566
        Count = Item.Odds.Count; // expect: PCS0566
        Count = Item.Tags.Count; // expect: PCS0566
        Item = new ItemData(); // expect: PCS0560
        Item = new() { Price = 2 }; // expect: PCS0560
        Item = GD.Load<ItemData>("uid://c5r1kq"); // expect: PGC0003
    }
}
