using PurrNet.Cheetah;

public class Health : SimulatedIdentity
{
    public int hp = 3;
    public int falls;

    [On<Events.Touched>]
    void Landed(Events.Touched touched)
    {
        if (touched.other.GetComponent<Spikes>().damage > 0) // expect: PCS0938
            falls += 1;
    }
}
