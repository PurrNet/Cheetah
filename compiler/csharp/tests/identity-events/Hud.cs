using PurrNet.Cheetah;
using UnityEngine;

// Plain C#: what it subscribes is Unity's, and it hears each raise as a shown line plays it
public class Hud : MonoBehaviour
{
    public Combatant shown;
    public int lastHurt;
    public bool over;
    public int deathsHeard;

    void OnEnable()
    {
        shown.Hurt += Show;
        shown.Died += Gone;
        Combatant.AnyDied += Counted;
    }

    void Show(int amount)
    {
        lastHurt = amount;
    }

    void Gone(Combatant dead)
    {
        over = true;
    }

    void Counted(int hits)
    {
        deathsHeard += 1;
    }
}
