using PurrNet.Cheetah;

// The properties read through another object
public class Buyer : SimulatedIdentity
{
    public Stall stall;
    public int seen, spare;

    [Simulate]
    void Look()
    {
        if (stall != null && stall.CanPay)
            seen++;
        if (stall != null)
            spare = stall.Spare;
    }
}
