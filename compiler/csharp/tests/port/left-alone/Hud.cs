using UnityEngine;
using UnityEngine.UI;

// The lives left, on the screen.
public class Hud : MonoBehaviour
{
    public Text label;
    public int shown;

    void Update()
    {
        label.text = "Lives: " + shown;
    }
}
