using PurrNet.Cheetah;

// Properties read of a Mount that may be a Mule, whose own can't be read here: said where they're read
public class Weigher : SimulatedIdentity
{
    public Mount mount;
    public int weight;

    [Simulate]
    void Weigh()
    {
        if (mount == null)
            return;
        weight = mount.Weight;
        weight += mount.Previous().Weight; // expect: PCS0528
        weight += mount.Counted; // expect: PCS0517
        weight += mount?.Shown ?? 0; // expect: PCS0517
        weight += mount.Kept; // expect: PCS0517
        weight += mount.Pace; // expect: PCS0517
        weight += mount.Hurry; // expect: PCS0517
    }
}
