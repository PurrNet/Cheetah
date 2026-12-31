using UnityEngine;

public class Bow : Weapon
{
    public int edge = 7;             // A column of its own
    public GameObject arrow;
    public new string name = "bow";  // ...and not the asset's name

    public override int Cost => 5;

    public override int Hit(int level)
    {
        if (level > 3) return edge;
        return damage;
    }
}
