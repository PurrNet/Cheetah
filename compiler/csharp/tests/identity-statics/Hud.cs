using UnityEngine;

// A plain script, as a HUD is. `Hub.Instance` is Unity's own static here, set by Hub's `Awake` on this machine, and
// the Hub it names has this frame's values: right as written. A static only the simulation's code sets (`Bank.Money`)
// is right as written too: Unity's side stores the match's value into it before any Update, from what the facts
// file says of the class's statics. Nothing is said of either.
public class Hud : MonoBehaviour
{
    public int shown;
    public int money;

    void Update()
    {
        if (Hub.Instance != null) shown = Hub.Instance.mark;
        money = Bank.Money;
    }
}
