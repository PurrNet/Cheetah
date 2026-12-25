using PurrNet.Cheetah;

public class Health : SimulatedIdentity
{
    public int hp = 5;

    public void Hurt(int by) => hp -= by;
}
