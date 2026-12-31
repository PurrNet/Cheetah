using PurrNet.Cheetah;

public abstract class Body : SimulatedIdentity
{
    public int hp;
    public bool Dead => hp <= 2;
    public virtual int Worth => hp;
    public int Twice() => hp * 2;
}
