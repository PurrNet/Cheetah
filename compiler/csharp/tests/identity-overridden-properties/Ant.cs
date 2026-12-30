using PurrNet.Cheetah;

// What only a command of a class under it calls: a plain ant needs no Crumb
public class Ant : SimulatedIdentity
{
    public int level = 2, carried;

    public virtual int Rank => level;

    protected void Carry() => carried = GetComponent<Crumb>().weight * Rank;
}
