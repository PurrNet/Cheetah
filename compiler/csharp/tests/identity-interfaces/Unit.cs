using PurrNet.Cheetah;

public class Unit : SimulatedIdentity, IDamageable
{
    public int health = 10;
    public int hits;

    public virtual void TakeDamage(int amount, Unit from)
    {
        health -= amount;
        hits++;
    }

    public int Health => health;

    public virtual int Armor => 0;
}
