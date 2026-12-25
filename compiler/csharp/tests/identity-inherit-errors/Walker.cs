using PurrNet.Cheetah;

// Unity's Update, unmarked, on a class others derive from: plain C#, which Unity runs, as any unmarked message is.
// The advice marks it as it is declared, `protected virtual`.
public class Walker : SimulatedIdentity
{
    public int steps;

    protected virtual void Update()
    {
        steps += 1; // expect: PCS0506
    }
}
