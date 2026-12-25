// The board keeps orders of every class in a list, and one in a field that is `null` at first and again later, and
// calls them through the interface. `way` says how the list is made: two ways, to the same list.

using System.Collections.Generic;
using PurrNet.Cheetah;

public class Board : SimulatedIdentity
{
    public Worker first;
    public Worker second;
    public int way;
    public int ticks;
    public List<IOrder> orders = new List<IOrder>();
    public IOrder current;
    public int total, hauls, waits, nulls, heavy;

    [Simulate] public void OnTick()
    {
        ticks++;
        if (ticks == 2)
            Fill();
        total = 0;
        foreach (var order in orders)
        {
            order.Carry(first, second); // expect: PCS0938
            total += order.Cost();
            if (order is Haul)
                hauls++;
            if (order is Wait)
                waits++;
        }
        foreach (var order in orders)
            order.Age();
        if (current == null)
        {
            nulls++;
            if (ticks == 3)
                current = new Mend(6);
        }
        else
        {
            current.Carry(second, first);
            if (((Order)current).Heavy)
                heavy++;
            if (ticks == 5)
                current = null;
        }
    }

    void Fill()
    {
        if (way == 1)
        {
            orders.Add(new Haul(3, 2));
            orders.Add(new Mend(4));
            orders.Add(new Rush(2));
            orders.Add(new Wait { ticks = 5 });
        }
        else
        {
            // Each place first holds a value of another class, with fields that one has and the last one doesn't
            orders.Add(new Rush(9));
            orders.Add(new Wait { ticks = 7 });
            orders.Add(new Haul(5, 5));
            orders.Add(new Haul(1, 1));
            orders[0] = new Haul(3, 2);
            orders[1] = new Mend(4);
            orders[2] = new Rush(2);
            orders[3] = new Wait { ticks = 5 };
        }
        way = 0;
    }
}
