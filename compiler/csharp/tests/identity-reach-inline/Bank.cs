using PurrNet.Cheetah;

public class Bank : SimulatedIdentity
{
    public int coins = 12;

    // `n` where there are that many, none where there aren't
    public int Take(int n)
    {
        if (coins < n)
            return 0;
        coins -= n;
        return n;
    }
}
