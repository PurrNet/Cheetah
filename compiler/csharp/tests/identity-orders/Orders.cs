// A closed hierarchy of the game's own data: an interface, an abstract class under it, the classes under that, and
// one class that implements the interface alone. Each is made in code; the board keeps values of all of them in one
// list and one field, and calls them through the interface.

public interface IOrder
{
    void Carry(Worker by, Worker helper);
    int Cost();
    void Age();
}

public abstract class Order : IOrder
{
    protected int weight;

    protected Order(int weight)
    {
        this.weight = weight;
    }

    // A property of the class at the top, and a method no class answers its own way
    public bool Heavy => weight > 5;

    public int Weight() => weight;

    public abstract void Carry(Worker by, Worker helper);

    // A body in the class at the top, which `Mend` runs as its own
    public virtual int Cost()
    {
        return weight;
    }

    // ...and one that does nothing, which only `Rush` answers its own way
    public virtual void Age() { }
}

public class Haul : Order
{
    int trips;

    public Haul(int weight, int trips) : base(weight)
    {
        this.trips = trips;
    }

    public override void Carry(Worker by, Worker helper)
    {
        for (int i = 0; i < trips; i++)
            by.Tire(weight);
    }

    // The body above it, by `base`
    public override int Cost() => base.Cost() * trips;
}

public class Rush : Haul
{
    // Set where a Rush is made, and in no value of another class
    int bonus = 2;

    public Rush(int weight) : base(weight, 1) { }

    // Haul's body, then the other entity handed
    public override void Carry(Worker by, Worker helper)
    {
        base.Carry(by, helper);
        helper.Tire(bonus);
    }

    // A change of its own field: the list's element is changed where it is kept
    public override void Age()
    {
        bonus++;
    }
}

public class Mend : Order
{
    public Mend(int weight) : base(weight) { }

    public override void Carry(Worker by, Worker helper)
    {
        by.Heal(weight);
    }
}

public class Wait : IOrder
{
    public int ticks;

    public void Carry(Worker by, Worker helper)
    {
        if (ticks == 0)
            helper.Heal(1);
    }

    public int Cost() => 0;

    public void Age()
    {
        if (ticks > 0)
            ticks--;
    }
}
