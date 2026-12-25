using PurrNet.Cheetah;

// Two levels down and sealed, overriding Armor and MaxHealth alone: Harvester's Tick and TakeDamage, which read
// them, run for an Elite as copies that read these.
public sealed class Elite : Harvester
{
    public int rank = 1;

    protected override int Armor() => 1 + rank;

    public override int MaxHealth => 70 + rank;
}
