using UnityEngine;
using UnityEngine.UI;

// Spends the bank's money where the player builds, and shows what is left: left alone for its text, and what it
// spends is the simulation's.
public class Builder : MonoBehaviour
{
    public Text label;

    void Update()
    {
        if (Input.GetKeyDown(KeyCode.Space))
            Bank.Money -= 10;
        label.text = "Money: " + Bank.Money;
    }
}
