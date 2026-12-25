using PurrNet.Cheetah;

// The coins of the match: a static the simulation's code uses, which it keeps, one value for the match
public class Bank : SimulatedIdentity
{
    public static int Money = 20;

    [Simulate]
    void Earn()
    {
        Money += 1; // expect: PCS0931
    }
}
