using PurrNet.Cheetah;

// Asks its own entity for an interface its class implements
public class Stone : SimulatedIdentity, IReach
{
    public int count;

    public void Reach() => count++;

    [Simulate]
    void Tick()
    {
        if (GetComponent<IReach>() != null) count++; // expect: PCS0504
        Reach();
    }
}
