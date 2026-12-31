using PurrNet.Cheetah;

public class Booth : SimulatedIdentity
{
    public Fee fee;
    public virtual string Words() => "closed";
}
