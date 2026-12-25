using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

// Loops over what it finds, in a method a class under it overrides and calls as `base.Counts()`
public class Tally : SimulatedIdentity
{
    public int total;

    [Simulate]
    protected virtual void Counts()
    {
        foreach (var body in FindAll<Body>()) total += body.shoved;
    }
}
