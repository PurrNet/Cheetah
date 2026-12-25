using PurrNet.Cheetah;

// Its code never names `transform`: its GameObject's Transform is no part of the match
public class Still : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() => ticks++;
}
