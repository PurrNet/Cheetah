using System.Collections.Generic;
using PurrNet.Cheetah;

// ...and where no line before it could make the call: a `for` loop's test and step, under a `??`, a `?.` and a `switch`
// expression, a list it gives, a place it may change that a `+=` adds to, and an element of a list the call adds it to
public class Drawer : SimulatedIdentity
{
    public Pile pile, none;
    public Drawer other;
    public int ticks, looped, stepped, either, asked, missing, arm, listed, seen, handed, last, kept, found;

    [Simulate]
    void Draws()
    {
        ticks++;
        other = this;
        // A `for` loop's test and its step, made each time round
        for (int i = 0; pile.Reserve(); i++) // expect: PCS0905 PCS0938
            if (i == 2) break;
            else looped++;
        for (int left = 9; left > 4; left -= pile.Step(2))
            stepped++;
        // Made only where the one before it gives none
        either = pile.Peel() ?? pile.Draw();
        asked = pile?.Draw() ?? 0;
        missing = none?.Draw() ?? -5;
        arm = ticks switch { 1 => pile.Draw(), 2 => pile.Draw() * 10, _ => -1 };
        // A list it gives
        listed = pile.Cards(1).Count;
        // `other` is this Drawer: C# reads `seen` before the call that changes it, and adds to what it read
        seen += other.Step(); // expect: PCS0906
        seen = seen % 7 * 10 + other.Step();
        // The list is one, wherever it is named: what the call adds is in it
        handed = pile.cards[pile.Put(ticks * 5)]; // expect: PCS0902
        // What a call gives, asked of and read once
        kept = pile.Top()?.left ?? -1; // expect: PCS0902
        found = (none ?? pile.Top()).Draw(); // expect: PCS0938
        last = pile.left; // expect: PCS0902
    }

    public int Step()
    {
        seen += 1;
        return seen;
    }
}
