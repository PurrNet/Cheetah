using PurrNet.Cheetah;

public class Tower : SimulatedIdentity
{
    public int floors;
    public int health;

    [Simulate]
    void Grow() { floors++; health++; }
}
