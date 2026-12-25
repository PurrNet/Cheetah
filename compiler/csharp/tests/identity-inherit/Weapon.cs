using PurrNet.Cheetah;

// An abstract class: no entity is only a Weapon. Its Tick calls an abstract method and reads an abstract property,
// so it runs as one system for each class under it, each calling its own Fire and reading its own Range.
public abstract class Weapon : SimulatedIdentity
{
    public int level = 1;
    public int timer;
    public int shots;
    public int reach;

    [Simulate]
    void Tick()
    {
        reach += Range;
        timer -= 1;
        if (timer <= 0)
        {
            timer = 3;
            Fire();
            shots++;
        }
    }

    protected abstract void Fire();

    protected abstract int Range { get; }

    public virtual int Power() => level;
}
