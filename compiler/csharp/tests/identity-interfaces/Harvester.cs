using PurrNet.Cheetah;

// Implements IDamageable as a Unit, with its own TakeDamage and Armor
public class Harvester : Unit
{
    public int carried;

    public override void TakeDamage(int amount, Unit from)
    {
        base.TakeDamage(amount - Armor, from);
        carried = 0;
    }

    public override int Armor => 1;
}
