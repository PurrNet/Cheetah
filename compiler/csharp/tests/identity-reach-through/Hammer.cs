using PurrNet.Cheetah;

public class Hammer : SimulatedIdentity
{
    public Mole target;

    [Simulate]
    void Swing()
    {
        if (target != null)
            target.Hit(1); // expect: PCS0904
    }
}
