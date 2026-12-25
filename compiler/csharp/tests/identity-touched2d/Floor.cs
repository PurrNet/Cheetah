// The floor: what lands on it counts itself here, through the touch's `other`.

using PurrNet.Cheetah;

public class Floor : SimulatedIdentity
{
    public int landed;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        tag = "Ground";
    }
}
