using PurrNet.Cheetah;

// Beside a beast, or on its own: what it reads of one that may not be there
public class Collar : SimulatedIdentity
{
    public int ticks, weight, reach, plain, found, foundReach, hp;
    public float edge, foundEdge;

    [Simulate]
    void Ask()
    {
        ticks++;
        weight = GetComponent<BigPup>()?.Weight ?? -1; // expect: PCS0901
        reach = GetComponent<BigPup>()?.Reach ?? -1; // expect: PCS0901
        // The Beast's: a Blob has none of its own
        plain = GetComponent<Blob>()?.Weight ?? -1; // expect: PCS0901
        edge = GetComponent<BigPup>()?.Edge ?? -1; // expect: PCS0901
    }

    [Simulate]
    void Look()
    {
        found = foundReach = -1;
        foundEdge = -1;
        if (TryGetComponent(out BigPup big)) // expect: PCS0901
        {
            found = big.Weight;
            foundReach = big.Reach;
            foundEdge = big.Edge;
        }
    }

    // One it changes, whose own class has the property
    [Simulate]
    void Feed()
    {
        if (TryGetComponent(out BigPup big)) // expect: PCS0901
        {
            big.fed++;
            hp = big.MaxHp + big.fed;
        }
    }
}
