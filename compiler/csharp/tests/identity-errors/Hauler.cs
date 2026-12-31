using PurrNet.Cheetah;

// Hands another object's Carton to Porter.Raise
public class Hauler : SimulatedIdentity
{
    public Carton carton;

    [Simulate]
    void Haul()
    {
        if (carton != null)
            Porter.Raise(ref carton);
    }
}
