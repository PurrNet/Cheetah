using PurrNet.Cheetah;

public class Miner : SimulatedIdentity
{
    public int dug;

    [Simulate]
    void Dig()
    {
        if (TryGetComponent(out Drill drill)) // expect: PCS0901
            dug += drill.Bite;
    }
}
