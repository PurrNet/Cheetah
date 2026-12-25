using UnityEngine;

// What a click on the shop buys, and whether it could: the click reads what buying says.
public class Shop : MonoBehaviour
{
    public int gold = 10;
    public int swords;

    void OnMouseDown()
    {
        if (!BuySword())
            Debug.Log("Not enough gold");
    }

    public bool BuySword()
    {
        if (gold < 3)
            return false;
        gold -= 3;
        swords += 1;
        return true;
    }
}
