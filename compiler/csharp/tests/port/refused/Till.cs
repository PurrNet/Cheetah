using UnityEngine;
using UnityEngine.UI;

// The shop's counter: says whether a sword was bought, and sells one back. Left alone for its text.
public class Till : MonoBehaviour
{
    public Shop shop;
    public Text label;

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.B) && shop.BuySword())
            label.text = "Bought";
        if (Input.GetKeyDown(KeyCode.S))
            shop.SellSword();
    }
}
