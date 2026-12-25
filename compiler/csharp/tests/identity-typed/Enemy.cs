using PurrNet.Cheetah;

public class Enemy : SimulatedIdentity
{
    public int health;
    public Enemy next;
    public Enemy last;

    // `this` in a method that runs for the class's own entities is known to be an Enemy: nothing is said
    [Simulate]
    void Close()
    {
        if (health > 100) next = this;
    }

    // In a method another calls, the entity is the one the caller hands it, a plain Entity: it is said
    [Simulate]
    void Ends()
    {
        if (health > 200) Destroy(End().gameObject); // expect: PCS0938
    }

    public Enemy End() => next != null ? next : this;

    // An event's field takes the reference as any field does
    [Simulate]
    void Strike()
    {
        if (next != null && health > 8) next.entity.Send(new Struck { by = this, damage = 1 });
    }

    [On<Struck>]
    void Hurt(Struck struck)
    {
        health -= struck.damage;
        last = struck.by;
    }
}
