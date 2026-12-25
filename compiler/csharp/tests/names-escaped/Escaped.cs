using PurrNet.Cheetah;

public enum Lamp { Off, Dim, Full }

public class Switch : SimulatedIdentity
{
    public Beacon beacon;
    public Lamp lamp;
    public int turns;
    public string name\u0055sed = "\u0053witch";

    [Simulate]
    void Turn()
    {
        beacon.wanted\u0054ag = "\u0042oss"; // expect: PCS0905 PCS0938
        beacon.L\u0069ght();
        switch (lamp)
        {
            case Lamp.Dim:
                turns++;
                goto case Lamp.Full;
            case Lamp.Full:
                turns += 2;
                break;
        }
    }
}
