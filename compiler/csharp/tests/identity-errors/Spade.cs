using PurrNet.Cheetah;

public class Spade : SimulatedIdentity
{
    public int Edge => GetComponent<Shield>().left;
}
