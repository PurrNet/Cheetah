using PurrNet.Cheetah;

public class Unit : SimulatedIdentity
{
    public int health = 10;
    public int speed;
    public Unit target;
    public int seen;

    public virtual int MaxHealth => 100;

    // Reads a property a class under overrides: the component's property is its own class's
    public int Doubled => MaxHealth * 2;

    // A virtual property with a `set`, whose override would set another class's fields
    public virtual int Speed { get => speed; set => speed = value; }

    [Simulate]
    protected virtual void Tick()
    {
        seen += Doubled; // expect: PCS0517
        seen += Speed; // expect: PCS0517
        Rest();
        // What class its own entity is: a virtual method each class overrides says it
        if (this is Harvester) // expect: PCS0534
            seen++;
        // A name for what a call works out, which the test would work out again
        if (Nearest() is Harvester near && near.carried > 0) // expect: PCS0534 PCS0902
            seen++;
        if (target == null) // expect: PCS0902
            return;
        target.Hurt(2); // expect: PCS0906
        // A virtual call through the entity as the tick started: which class it is, is asked of the entity now
        seen += target.Previous().Strength(); // expect: PCS0528
        // A virtual call whose override reaches more of its entity than the classes' own fields: handed that entity's
        // (its transform, which it moves)
        target.Push(); // expect: PCS0903
    }

    Unit Nearest() => target;

    protected virtual void Rest() => seen--;

    public virtual void Hurt(int amount) => health -= amount;

    public virtual void Push() => speed++;

    public virtual int Strength() => health;

    protected int Ping() => seen;

    [On<Events.Enabled>]
    void OnEnable() => seen++;

    // A class of the same tree on an entity that is a Unit: a Harvester is a Unit with more
    [On<Promoted>]
    void Promote(Promoted promoted) => AddComponent<Harvester>(); // expect: PCS0505
}
