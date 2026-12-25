using System.Collections.Generic;
using PurrNet.Cheetah;

// What the Drawer's lines change through a reference (Drawer.cs)
public class Pile : SimulatedIdentity
{
    public int left = 10;
    public List<int> cards = new List<int>();

    public int Draw()
    {
        left -= 1;
        cards.Add(left);
        return left;
    }

    public bool Reserve()
    {
        if (left <= 0)
            return false;
        left -= 1;
        return true;
    }
}
