using PurrNet.Cheetah;

public class Orc : SimulatedIdentity
{
    [Simulate]
    void Tick(ref Trace trace) => trace.steps = trace.steps * 10 + 2;
}
