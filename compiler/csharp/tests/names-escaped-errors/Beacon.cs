using PurrNet.Cheetah;

public class Beacon : SimulatedIdentity
{
    public int lit;

    [Simulate]
    void Glow() => lit++;
}
