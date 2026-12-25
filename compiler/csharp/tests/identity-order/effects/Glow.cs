using PurrNet.Cheetah;

public class Glow : SimulatedIdentity
{
    [Simulate]
    void Tick(ref Trace trace) => trace.steps = trace.steps * 10 + 1;
}
