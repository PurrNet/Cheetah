using PurrNet.Cheetah;

public class Health : SimulatedIdentity
{
    public int hp = 10;

    [Simulate]
    void Mend() => hp += 1;
}
