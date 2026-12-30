using PurrNet.Cheetah;

public class Mount : SimulatedIdentity
{
    public int load = 3;
    [Local] public int shown;

    public virtual int Weight => load;
    public virtual int Counted => load;
    public virtual int Shown => load;
    public virtual int Kept { get => load; set => load = value; }
    public virtual int Legs => 4;
    public virtual int Pace => 1;
    public int Hurry => Strides() * 2;
    protected virtual int Strides() => 2;
}
