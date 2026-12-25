using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.UI;

public partial class Hotbar : SimulatedIdentity
{
    public Health other;
    public int healAmount;
    public int ticks;
    public int given;
    public int bumps;
    public Text label;

    int NextHeal() => ++given;

    void Bump() { bumps++; }

    [Simulate]
    void Update()
    {
        ticks++;
        // Inventory/Hotbar.cs:82: each script of this object with a `Heal`, Health's and Shield's
        SendMessage("Heal", healAmount, SendMessageOptions.DontRequireReceiver); // expect: PCS0901
        // Another object's: its Health's `OnHit` and its Armor's
        if (ticks % 2 == 0)
            other.SendMessage("OnHit");
        // The value worked out once, before either hears it
        SendMessage("Heal", NextHeal()); // expect: PCS0901
        // Nothing hears `Drink`: the value is worked out all the same
        SendMessage("Drink", NextHeal(), SendMessageOptions.DontRequireReceiver);
        if (ticks == 1)
            SendMessage("Mark"); // expect: PCS0901
        // Shown, after the lines written again: the game's own line, at its own place
        View(() => label.text = "Healed " + given);
    }

    // The class's own method, called as its own
    [Simulate]
    void Tap() => gameObject.SendMessage("Bump");
}
