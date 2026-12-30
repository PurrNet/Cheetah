using PurrNet.Cheetah;

public class Lane : SimulatedIdentity
{
    public Runner first;
    public Lane next;
    public int? best;
}
