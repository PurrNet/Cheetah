using PurrNet.Cheetah;

// A simulated class with no `[Simulate]` methods, referenced by `Fader`'s `[After<Idle>]`
public class Idle : SimulatedIdentity
{
    public int value;
}
