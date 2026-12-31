using PurrNet.Cheetah;

public class Booth : SimulatedIdentity
{
    public Fee fee;
    public Toll toll;
    public virtual string Words() => "closed";
    public virtual string Sign => "no toll";
}
