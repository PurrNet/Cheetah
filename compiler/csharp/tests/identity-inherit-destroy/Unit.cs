using PurrNet.Cheetah;

public class Unit : SimulatedIdentity
{
    public int health;
    public Unit target;

    [Simulate]
    protected virtual void Tick()
    {
        if (health <= 0)
            Destroy(this);
        if (target != null && health == 1)
            Destroy(target);
    }
}
