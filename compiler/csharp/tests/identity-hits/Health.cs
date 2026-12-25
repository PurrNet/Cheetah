// An enemy's health, which a Hitbox takes from.

using PurrNet.Cheetah;

public class Health : SimulatedIdentity
{
    public int hp = 100;

    public void TakeDamage(int by) => hp -= by;
}
