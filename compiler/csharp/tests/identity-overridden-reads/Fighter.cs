using PurrNet.Cheetah;

// Every body a call of Power, Style or Reach can run is one of the game's, and each only reads
public abstract class Fighter : SimulatedIdentity
{
    public int strength;
    public abstract int Power();
    public virtual string Style => "plain";
    protected virtual int Reach(int from) => from + 1;
}
