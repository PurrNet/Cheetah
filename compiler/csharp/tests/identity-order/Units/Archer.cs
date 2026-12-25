using PurrNet.Cheetah;

public class Archer : SimulatedIdentity
{
    [Simulate]
    void Tick(ref Trace trace) => trace.steps = trace.steps * 10 + 7;
}
