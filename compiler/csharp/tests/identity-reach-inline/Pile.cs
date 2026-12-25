using System.Collections.Generic;
using PurrNet.Cheetah;

// What the Drawer's lines change through a reference
public class Pile : SimulatedIdentity
{
    public int left = 90;
    public Pile under;
    public List<int> cards = new List<int>();

    public int Draw()
    {
        left -= 1;
        cards.Add(left);
        return left;
    }

    public int? Peel()
    {
        left -= 1;
        if (left % 2 == 0)
            return null;
        return left;
    }

    public bool Reserve()
    {
        if (left <= 0)
            return false;
        left -= 1;
        return true;
    }

    public int Step(int by)
    {
        left -= by;
        return by;
    }

    public int Put(int card)
    {
        cards.Add(card);
        return cards.Count - 1;
    }

    public List<int> Cards(int more)
    {
        cards.Add(more);
        return cards;
    }

    // The pile under it, as it counts the asking
    public Pile Top()
    {
        left -= 1;
        return under;
    }
}
