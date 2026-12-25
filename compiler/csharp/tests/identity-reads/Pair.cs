using PurrNet.Cheetah;

public class Pair : SimulatedIdentity
{
    public Enemy target;
    public float sum;

    // Two fields in one statement: one read
    [Simulate]
    void Tick() => sum = target.health + target.armor; // expect: PCS0938
}
