using UnityEngine;

// This machine's own: it turns its panel by the helpers the simulation turns lamps by, and nothing is said of that
public class Menu : MonoBehaviour
{
    public GameObject panel, hint;

    void Update()
    {
        panel.Turn(true);
        panel.TurnBoth(hint, false);
        Turns.TurnAny(hint, true);
    }
}
