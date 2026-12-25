using PurrNet.Cheetah;

public class Taker : SimulatedIdentity
{
    public Pool pool;
    public Token token;

    [Simulate]
    void Take()
    {
        Token got = pool.Hand<Token>(token);
        if (got != null)
            got.uses++;
    }
}
