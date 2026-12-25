using PurrNet.Cheetah;

public class Blade : Weapon
{
    public int swings;

    protected override void Fire()
    {
        swings++;
        level = swings / 4 + 1;
    }

    protected override int Range => 1;
}
