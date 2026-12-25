using PurrNet.Cheetah;

public class Lone : SimulatedIdentity
{
    public Enemy target;
    public float sum;

    // One field: one read, what the others are measured against
    [Simulate]
    void Tick() => sum = target.health; // expect: PCS0938
}
