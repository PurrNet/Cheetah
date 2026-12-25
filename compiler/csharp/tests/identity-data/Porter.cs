// Another entity's data, changed through a reference to its identity: each change is made at that entity, in one
// step (an Edit), and a local that names one of its elements is written as that place wherever it is read. The
// hints are the ones any change of a class that holds lists has through a reference: the method is on one thread.

using PurrNet.Cheetah;
using UnityEngine;

public class Porter : SimulatedIdentity
{
    public Inventory target;
    public int carried;

    [Simulate]
    void Update()
    {
        if (target == null)
            return;
        target.slots[0].count += 1; // expect: PCS0905
        target.slots[0].name = "ported";
        target.hand.Take(1);
        Slot last = target.slots[target.slots.Count - 1]; // expect: PCS0902
        last.Take(1); // expect: PCS0905
        last.name = "last";
        carried += target.slots[0].count + last.count; // expect: PCS0902
        foreach (Slot slot in target.slots) // expect: PCS0902
            slot.count += 1; // expect: PCS0905
        foreach (Slot slot in target.slots) // expect: PCS0902
            slot.marks.Add(carried); // expect: PCS0905
        Inventory.Refill(target.slots[0], 3); // expect: PCS0905
        Inventory.Refill(last, 2); // expect: PCS0905
    }
}
