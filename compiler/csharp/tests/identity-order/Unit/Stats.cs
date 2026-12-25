using PurrNet.Cheetah;

public class Stats : SimulatedIdentity
{
    [Simulate]
    void Tick(ref Trace trace) => trace.steps = trace.steps * 10 + 4;
}
