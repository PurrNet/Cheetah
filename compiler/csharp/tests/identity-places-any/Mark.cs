using PurrNet.Cheetah;

// What the watcher looks at; its own code never names `transform`
public class Mark : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() => ticks++;
}
