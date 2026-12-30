using PurrNet.Cheetah;

public class Mount : SimulatedIdentity
{
    public int load = 3;
    [Local] public int shown;

    public virtual int Weight => load;
    public virtual int Counted => load;
    public virtual int Shown => load;
    public virtual int Kept { get => load; set => load = value; }
}
