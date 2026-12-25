using PurrNet.Cheetah;

public class AuraWeapon : WeaponBase
{
    public float radius = 2f;
    public float radiusPerLevel = 0.25f;
    public float shown, hit;

    // `level` is WeaponBase's, another component of the entity: each `get` is handed it, as a method is
    float CurrentRadius => radius + radiusPerLevel * (level - 1);
    public float Reach => CurrentRadius * 2f + Damage;

    protected override void Fire()
    {
        shown = CurrentRadius;
        hit = Damage;
        if (ticks % 4 == 0)
            level++;
    }
}
