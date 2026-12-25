// What a change through a reference inside a larger expression still refuses (tests/identity-reach-inline has what
// lowers): the simulation makes the call in an Edit on the line before, and each line here is one where that can't
// keep C#'s order. Each says which part, and the line to write.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Drawer : SimulatedIdentity
{
    public Pile pile;
    public Drawer other;
    public int seen, ticks;
    public List<int> kept = new List<int>();

    // (Each method of the Pile, called where it lowers: a statement of its own)
    [Simulate]
    void Draws()
    {
        pile.Draw(); // expect: PCS0905
        pile.Peel();
        pile.Reserve();
        pile.TakeAll();
    }

    // A `for` loop's test has no line before it that runs when it does
    [Simulate]
    void Loops()
    {
        for (int i = 0; pile.Reserve(); i++) // expect: PCS0528
            seen++;
    }

    // Inside a chain's lambda, which is a loop of its own (a list's ForEach is a `foreach`, whose body's lines lower)
    [Simulate]
    void Lambda() => seen = kept.Count(c => pile.Reserve()); // expect: PCS0550

    // Where C# makes it only under a `??`, a `?.` or a `switch` expression, under which no Edit is written
    [Simulate]
    void Either() => seen = pile.Peel() ?? pile.Draw(); // expect: PCS0528 PCS0905

    [Simulate]
    void Asked() => seen = pile?.Draw() ?? 0; // expect: PCS0528

    [Simulate]
    void Arm() => seen = ticks switch { 1 => pile.Draw(), _ => 0 }; // expect: PCS0528

    // Its value is a list, which no local made before the line holds
    [Simulate]
    void Listed() => seen = pile.TakeAll().Count; // expect: PCS0528

    // What stands before it on the line: an assignment, which is a statement of its own; the place a `+=` writes,
    // which the call may change (`other` may be this Drawer); a list the call changes
    [Simulate]
    void Assigns() => seen = (ticks = 2) + pile.Draw(); // expect: PCS0528 PCS0200

    [Simulate]
    void Place() => seen += other.Step(); // expect: PCS0528

    [Simulate]
    void Handed() => seen = Sum(pile.cards, pile.Draw()); // expect: PCS0528 PCS0902

    static int Sum(List<int> cards, int n) => cards.Count + n;

    public int Step()
    {
        seen += 1;
        return seen;
    }

    [Simulate]
    void Steps() => other.Step(); // expect: PCS0906
}
