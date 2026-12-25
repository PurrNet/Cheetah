using System.Collections.Generic;
using PurrNet.Cheetah;

// Each line calls a method of another object that changes it, inside a larger expression: the simulation makes the
// call in an Edit of that entity on the line before, into a local the line reads, in C#'s order
public class Hand : SimulatedIdentity
{
    public Deck deck, pile, stack;
    public Shop shop;
    public Bank bank;
    public Card fallback;
    public List<int> cards = new List<int>();
    public List<int> slots = new List<int> { 0, 0 };
    public int ticks, first, both, seen, reserved, peeled, picked, total, odd, late, taken, paid, slot0, slot1, bare;
    public bool ready;

    [Simulate]
    void Play()
    {
        ticks++;
        ready = !ready;
        // An argument of another call
        cards.Add(deck.Draw()); // expect: PCS0938
        first = cards[cards.Count - 1];
        // Two on a line: the first is made first
        both = deck.Draw() * 100 + deck.Draw();
        // What C# reads before the call is what was there before it
        seen = deck.left * 100 + deck.Draw(); // expect: PCS0902
        // Under `&&`: made only where `ready` holds
        if (ready && deck.Reserve())
            reserved++;
        // `??` of a value that may be none, and of a reference
        var p = deck.Peel() ?? -1;
        peeled = p;
        var card = deck.Pick() ?? fallback;
        picked = card.worth; // expect: PCS0938
        // A ScriptableObject's asset, kept in a local of its own (the corpus's `CardData card = deck.Draw();`)
        CardArt art = deck.Show();
        if (art == null)
            bare++;
        // `+=`, and under `?:`: made only where the test holds
        total += shop.Buy(3); // expect: PCS0938
        // The place a `+=` writes is named before the call: the slot of what was left before it
        slots[stack.left % 2] += stack.Draw(); // expect: PCS0902 PCS0938
        slot0 = slots[0];
        slot1 = slots[1];
        odd = ticks % 2 == 1 ? shop.Buy(1) : 0;
        // An `else if`'s test: made only where the `if`'s doesn't hold
        if (ticks == 2)
            late = 1;
        else if (shop.Buy(0) == 0)
            late = 2;
        // A `while`'s test, made each time round
        while (pile.Reserve()) // expect: PCS0938
            taken++;
        if (Pay())
            paid++;
        if (!shop.TryBuy(out int gained)) return;
        total += gained;
        if (ready && shop.TryBuy(out var extra))
            total += extra;
    }

    bool Pay()
    {
        return bank.Take(5) > 0; // expect: PCS0938
    }
}
