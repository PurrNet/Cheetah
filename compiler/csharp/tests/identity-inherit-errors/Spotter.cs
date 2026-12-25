using PurrNet.Cheetah;

public class Spotter : SimulatedIdentity
{
    public Flasher target;

    [Simulate]
    void Look()
    {
        if (target == null)
            return;
        target.Hurt(2); // expect: PCS0508
    }
}
