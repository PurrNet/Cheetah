using PurrNet.Cheetah;

public class Marshal : SimulatedIdentity
{
    public int seen;

    // After every racer's, a champion's own among them
    [Simulate, After<Racer>] void Watch() { seen++; }
}
