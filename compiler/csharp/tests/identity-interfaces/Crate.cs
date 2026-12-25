using PurrNet.Cheetah;

// Two interfaces, an auto-property for one's Armor, and a TakeDamage that reads the Unit it is handed
public class Crate : SimulatedIdentity, IDamageable, IUsable
{
    public int hp = 10;
    public int dents;

    public int Armor { get; set; } = 2;

    public void TakeDamage(int amount, Unit from)
    {
        hp -= amount;
        dents += from.health > 35 ? 2 : 1;
    }

    public int Health => hp;

    public int Use(int times) => times * 2;
}
