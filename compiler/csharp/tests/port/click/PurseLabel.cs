using UnityEngine;
using UnityEngine.UI;

// The purse's label, and the button that gives a coin back
public class PurseLabel : MonoBehaviour
{
    public Text label;

    void Update()
    {
        label.text = "Coins: " + Purse.Coins;
    }

    public void GiveBack()
    {
        Purse.Coins += 1;
    }
}
