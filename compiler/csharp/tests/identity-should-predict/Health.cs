using PurrNet.Cheetah;

public class Health : SimulatedIdentity
{
    public int hp = 10;
    public bool Alive => hp > 0;
}
