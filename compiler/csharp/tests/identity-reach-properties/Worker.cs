using PurrNet.Cheetah;

public abstract class Worker : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    protected virtual void Tick()
    {
        ticks++;
    }
}
