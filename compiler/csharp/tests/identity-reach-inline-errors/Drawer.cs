// What a change through a reference inside a larger expression still refuses (tests/identity-reach-inline has what
// lowers, which is every place C# has a line run in turn): the lambda of a chain, which may be made for an element any
// number of times or never, an assignment inside the same line, which is a statement of its own, and a list handed on
// before a call that adds to it, which C# would hand with what is added.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Drawer : SimulatedIdentity
{
    public Pile pile;
    public int seen, ticks;
    public List<int> kept = new List<int>();

    // Inside a chain's lambda, which is a loop of its own (a list's ForEach is a `foreach`, whose body's lines lower)
    [Simulate]
    void Lambda() => seen = kept.Count(c => pile.Reserve()); // expect: PCS0550

    // An assignment is a statement of its own
    [Simulate]
    void Assigns() => seen = (ticks = 2) + pile.Draw(); // expect: PCS0200 PCS0905

    // ...and so it is where a lambda gives it
    [Simulate]
    void Gives()
    {
        System.Func<int> next = () => ticks += 1; // expect: PCS0200
        seen = next(); // expect: PCS0936
    }

    // A list handed on before a call that adds to it: another's, this object's own, one an extension is called on
    [Simulate]
    void Hands()
    {
        seen = Sum(pile.cards, pile.Draw()); // expect: PCS0528 PCS0902 PCS0905
        seen += Sum(kept, Keeps(3)); // expect: PCS0528
        seen += kept.Most(Keeps(4) + 1); // expect: PCS0528
        // (Worked out before, or a list the call leaves alone: each as C# has it)
        var drawn = pile.Draw();
        seen += Sum(pile.cards, drawn) + Sum(kept, pile.Draw()) + Sum(more: Keeps(5), of: kept); // expect: PCS0902
    }

    static int Sum(List<int> of, int more) => of.Count * 100 + more;

    int Keeps(int card)
    {
        Keep(card);
        return card;
    }

    void Keep(int card) => kept.Add(card);
}

public static class Lists
{
    public static int Most(this List<int> of, int more) => of.Count > more ? of.Count : more;
}
