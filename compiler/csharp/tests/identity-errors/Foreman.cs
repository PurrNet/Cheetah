using PurrNet.Cheetah;

public class Foreman : SimulatedIdentity
{
    public int seen;

    [Simulate]
    void Look() => Ask(this);

    static void Ask(Foreman foreman) => foreman.Check();

    void Check()
    {
        if (TryGetComponent(out Spade spade)) // expect: PCS0901
            seen = spade.Edge;
    }
}
