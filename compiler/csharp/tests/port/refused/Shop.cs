using UnityEngine;

// What a button buys, and whether it could; and a sword sold back, with what is left.
public class Shop : MonoBehaviour
{
    public int gold = 10;
    public int swords;

    public bool BuySword()
    {
        if (gold < 3)
            return false;
        gold -= 3;
        swords += 1;
        return true;
    }

    public int SellSword()
    {
        if (swords == 0)
            return gold;
        swords -= 1;
        gold += 2;
        return gold;
    }
}
