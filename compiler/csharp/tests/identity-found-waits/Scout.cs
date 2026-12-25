using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// Methods other code calls that loop over what they find, in a class that starts no coroutine: the method the
// simulation runs is handed the foes and hands them on, and its schedule is the one it would have with the loops
// written in it (threads.expected: across threads).
public class Scout : SimulatedIdentity
{
    public int above, most, strong, marks;

    [Simulate] public void OnTick()
    {
        above = Above(2);
        most = Strongest();
        strong = Strong;
    }

    int Above(int rank)
    {
        int n = 0;
        foreach (var foe in FindAll<Foe>())
            if (foe.rank > rank) n += 1;
        return n;
    }

    // A method that loops and hands the foes on to another that does: 90 once a foe is above 8
    int Strongest()
    {
        if (Above(8) > 0) return 90;
        return FindAll<Foe>().Max(f => f.rank);
    }

    // A property's `get` that loops
    int Strong => FindAll<Foe>().Count(f => f.rank > 2);

    // Called for this scout by another object (the sweeper): one that reads it, and one that changes it
    public int Told() => most * 10 + FindAll<Foe>().Count(f => f.rank < most);

    public void Mark()
    {
        foreach (var foe in FindAll<Foe>())
            if (foe.rank > 3) marks += 1;
    }
}
