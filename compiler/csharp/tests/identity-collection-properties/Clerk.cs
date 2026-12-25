using PurrNet.Cheetah;

// Changes the Inventory's list through the property of the list's own type, through a reference: an Edit of the
// Inventory, as a change of `slots` there would be
public class Clerk : SimulatedIdentity
{
    public Inventory inventory;
    public int ticks;

    [Simulate]
    void Tidy()
    {
        ticks++;
        if (inventory == null) // expect: PCS0905
            return;
        if (ticks % 3 == 0)
            inventory.Raw.Add(new ItemStack { item = 100 + ticks, count = 1 });
        if (ticks % 5 == 0)
            inventory.Raw.RemoveAt(0);
    }
}
