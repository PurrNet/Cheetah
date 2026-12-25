using PurrNet.Cheetah;

// What the climber goes under
public class Mark : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() => ticks++;
}
