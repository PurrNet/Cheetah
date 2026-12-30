using PurrNet.Cheetah;

public class Digger : SimulatedIdentity
{
    public int dug;

    [Simulate]
    void Dig()
    {
        if (TryGetComponent(out Spade spade)) // expect: PCS0901
            dug += spade.Edge;
    }
}
