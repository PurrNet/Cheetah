using PurrNet.Cheetah;

public class Unit : SimulatedIdentity
{
    [Simulate]
    void Walk(ref Trace trace) => trace.steps = trace.steps * 10 + 5;

    [Simulate]
    void Aim(ref Trace trace) => trace.steps = trace.steps * 10 + 6;
}
