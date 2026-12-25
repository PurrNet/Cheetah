using PurrNet.Cheetah;

// One level down: an override of the entry that calls the base's, one of a method called through references, and
// one of a method the base's code calls on its own entity. `state` is the base's protected field.
public class Harvester : Unit
{
    public int carried;
    public int hits;

    [Simulate]
    protected override void Tick()
    {
        base.Tick();
        carried += Armor();
        if (carried > 5)
            state = 1;
    }

    public override void TakeDamage(int amount, Unit from)
    {
        base.TakeDamage(amount, from);
        hits++;
        carried = 0;
    }

    protected override int Armor() => 1;

    public override int MaxHealth => 80;
}
