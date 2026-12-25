// A method with type parameters of a simulated class, which the simulation reaches: refused at its call and at the
// change its body makes, each saying what to write for the type it is called with

using PurrNet.Cheetah;

public class Pool : SimulatedIdentity
{
    public int handed;

    [Simulate]
    void Settle()
    {
        if (handed > 100)
            Count();
    }

    public void Count()
    {
        handed++;
    }

    public T Hand<T>(T kept) where T : SimulatedIdentity
    {
        Count(); // expect: PCS0506
        return kept;
    }
}
