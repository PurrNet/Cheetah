using PurrNet.Cheetah;

// A class others derive from. Its [Simulate] Tick runs for every Unit that doesn't override it (a system `without
// Harvester`), and as `base.Tick()` in the overrides. TakeDamage, called through a reference, runs the body of the
// entity's own class; Armor and MaxHealth, on the entity's own, its class's (a copy of the code for each class that
// has other ones).
public class Unit : SimulatedIdentity
{
    public int health = 10;
    public int ticks;
    protected int state;
    public Unit target;
    public Weapon gear;
    public int power;
    public int seen;
    public int cap;
    public int prior;

    // A virtual property: the one of the entity's class, read on its own entity and through a reference
    public virtual int MaxHealth => 100;

    [Simulate]
    protected virtual void Tick()
    {
        ticks++;
        cap = MaxHealth;
        // A virtual method with a value, called through a reference: the body of the weapon's class
        if (gear != null)
            power = gear.Power();
        // What class the target is, asked through the reference
        var other = target as Harvester;
        if (other != null && other.hits > 0)
            seen += 10;
        if (target is Harvester)
            seen += 100;
        if (target is Harvester harvester && harvester.carried > 3)
            seen++;
        if (target != null && target.MaxHealth < 90) // expect: PCS0902
            seen += 1000;
        // ...and as the tick started
        if (target.Previous() != null)
            prior = target.Previous().MaxHealth;
        if (target != null && ticks % 3 == 0) // expect: PCS0902
            target.TakeDamage(2, this);
    }

    public virtual void TakeDamage(int amount, Unit from)
    {
        health -= amount - Armor();
        if (health <= 0)
            state = 2;
    }

    protected virtual int Armor() => 0;
}
