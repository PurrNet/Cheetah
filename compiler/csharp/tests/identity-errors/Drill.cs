using PurrNet.Cheetah;

public class Drill : SimulatedIdentity
{
    public int Bite => GetComponent<Shield>().left;
}
