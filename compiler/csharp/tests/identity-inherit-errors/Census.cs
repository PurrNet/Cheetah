using PurrNet.Cheetah;

// A row of Harvesters holds Harvester alone, not the Unit above it
public class Census : SimulatedIdentity
{
    public int total;

    [Simulate]
    void Count()
    {
        foreach (var harvester in FindAll<Harvester>())
            total += harvester.health; // expect: PCS0525
    }
}
