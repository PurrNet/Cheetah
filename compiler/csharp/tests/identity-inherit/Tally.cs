using PurrNet.Cheetah;

// A loop over every Unit, the classes under it too, asking each what class it is.
public class Tally : SimulatedIdentity
{
    public int total;
    public int harvesters;
    public int carried;
    public int plain;

    [Simulate]
    void Count()
    {
        total = 0;
        harvesters = 0;
        carried = 0;
        plain = 0;
        foreach (var unit in FindAll<Unit>())
        {
            total += unit.health;
            if (unit is Harvester)
                harvesters++;
            if (unit is Harvester harvester)
                carried += harvester.carried;
            if (unit is not Harvester)
                plain++;
        }
    }
}
