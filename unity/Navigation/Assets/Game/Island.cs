using PurrNet.Cheetah;

// Ground with a NavMesh of its own, baked in its prefab: where the match spawns one, it's walked
public class Island : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() => ticks++;
}
