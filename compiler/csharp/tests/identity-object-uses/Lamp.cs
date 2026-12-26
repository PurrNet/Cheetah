using PurrNet.Cheetah;

// Counts the ticks it is on
public class Lamp : SimulatedIdentity
{
    public int lit;

    [Simulate]
    void Glow() => lit += 1;
}
