using PurrNet.Cheetah;

// A static the simulation keeps, changed by a method nothing the simulation runs reaches: the fix makes it a command
public class Treasury : SimulatedIdentity
{
    public static int Gold = 5;

    [Simulate]
    void Keep()
    {
        if (Gold < 0)
            Gold = 0;
    }

    public void Donate(int amount)
    {
        Gold += amount;
    }
}
