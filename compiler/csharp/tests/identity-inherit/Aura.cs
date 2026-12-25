using PurrNet.Cheetah;

public class Aura : Weapon
{
    public int radius = 2;
    public int pulses;

    protected override void Fire()
    {
        pulses += radius * level;
    }

    protected override int Range => radius;

    public override int Power() => base.Power() * radius;
}
