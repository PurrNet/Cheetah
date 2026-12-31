using PurrNet.Cheetah;

// One of the bodies a call of Power can run takes a blade out
public abstract class Fighter : SimulatedIdentity
{
    public int strength;
    public abstract int Power();
}
