using PurrNet.Cheetah;

public class Enemy : SimulatedIdentity
{
    public int health;
    public int leaves;      // The tick at which it stops being an Enemy: 0 for never
    public int age;

    [Simulate]
    void Ages()
    {
        age++;
        if (age == leaves) RemoveComponent<Enemy>();
    }
}
