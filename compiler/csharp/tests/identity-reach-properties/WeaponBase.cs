using PurrNet.Cheetah;

public abstract class WeaponBase : SimulatedIdentity
{
    public int level = 1;
    public int ticks;
    public float baseDamage = 2f;

    public float Damage => baseDamage * (1f + 0.2f * (level - 1));

    [Simulate]
    protected virtual void Tick()
    {
        ticks++;
        Fire();
    }

    protected abstract void Fire();
}
