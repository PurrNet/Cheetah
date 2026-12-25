using PurrNet.Cheetah;

public class Watcher : SimulatedIdentity
{
    public AuraWeapon aura;
    public float seen;

    [Simulate]
    void Look()
    {
        if (aura != null)
            seen = aura.Reach;
    }
}
