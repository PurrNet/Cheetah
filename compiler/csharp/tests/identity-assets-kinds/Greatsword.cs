using UnityEngine;

[CreateAssetMenu]
public sealed class Greatsword : Sword
{
    public float length = 2.5f;

    public override int Hit(int level) => base.Hit(level) + 10;
    public override float Reach() => base.Reach() + length;

    public override void Land(Fighter on, int times)
    {
        base.Land(on, times);
        on.far += length;
    }
}
