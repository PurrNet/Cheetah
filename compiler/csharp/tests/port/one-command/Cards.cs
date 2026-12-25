using UnityEngine;

public class Cards : MonoBehaviour
{
    public Fighter owner;
    public int inHand = 5;
    public int discarded;

    public void DiscardAll()
    {
        discarded += inHand;
        inHand = 0;
    }

    // A button's: a card played, paid from its owner's energy
    public void Play()
    {
        if (inHand == 0)
            return;
        inHand--;
        owner.Spend(1);
    }
}
