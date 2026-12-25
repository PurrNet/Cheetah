using PurrNet.Cheetah;

public class Trio : SimulatedIdentity
{
    public Enemy target;
    public float sum;

    // Three fields in three statements, nothing between them that changes anything: one read
    [Simulate]
    void Tick()
    {
        float health = target.health; // expect: PCS0938
        float armor = target.armor;
        sum = health + armor + target.at.x;
    }
}
