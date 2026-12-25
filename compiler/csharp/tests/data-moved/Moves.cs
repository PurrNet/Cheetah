using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Card
{
    public int id, power;
    public string name = "";
    public List<int> played = new List<int>();

    public void Play(int tick) { played.Add(tick); power++; }
}

// A card is in one place at a time, and every line hands it on: a deck, a hand, a queue, a stack, a field, a dictionary
public class Moves : SimulatedIdentity
{
    List<Card> deck = new List<Card>(), hand = new List<Card>(), pile = new List<Card>(), spare = new List<Card>();
    Queue<Card> line = new Queue<Card>();
    Stack<Card> top = new Stack<Card>();
    Dictionary<int, Card> byId = new Dictionary<int, Card>();
    Card[] slots = { new Card { id = 91, power = 1 }, new Card { id = 92, power = 2 }, new Card { id = 93, power = 3 } };
    Card held = new Card { id = 90 };
    public int ticks, state, drawn, best, queued, stacked, mapped, shuffled, traded, sorted, all;

    int Roll(int below) { state = (state * 1103 + 12345) % 65536; return state % below; }

    static int Sum(List<Card> cards) { int sum = 0; foreach (var card in cards) sum = (sum * 7 + card.id * 3 + card.power + card.played.Count + card.name.Length) % 100003; return sum; }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (deck.Count < 4) for (int i = 0; i < 4; i++) deck.Add(new Card { id = ticks * 4 + i, power = Roll(9) });

        // Shuffled, with a local and with a tuple
        for (int i = deck.Count - 1; i > 0; i--)
        {
            int j = Roll(i + 1);
            var t = deck[i];
            deck[i] = deck[j];
            deck[j] = t;
        }
        (deck[0], deck[1]) = (deck[1], deck[0]);
        (slots[0], slots[1], slots[2]) = (slots[2], slots[0], slots[1]);
        slots[1].power++;
        shuffled = Sum(deck);
        traded = traded * 3 % 10007 + slots[0].id + slots[1].power;

        // Drawn from the top: named, removed, changed, stored
        Card draw = deck[0];
        deck.RemoveAt(0);
        draw.Play(ticks);
        draw.name = "d" + ticks % 3;
        hand.Add(draw);
        hand.Add(deck[deck.Count - 1]);
        deck.RemoveAt(deck.Count - 1);
        drawn = Sum(hand);

        // The best found, removed and used
        var strongest = hand.OrderByDescending(c => c.power).ThenBy(c => c.id).First();
        hand.Remove(strongest);
        strongest.power -= 2;
        best = best * 3 % 10007 + strongest.id;
        pile.Add(strongest);

        // The last put in its place
        if (hand.Count > 3) { hand[1] = hand[hand.Count - 1]; hand.RemoveAt(hand.Count - 1); }

        held = pile[0];
        pile.RemoveAt(0);
        held.power += 3;
        line.Enqueue(new Card { id = held.id, power = held.power });
        if (line.Count > 2)
        {
            var first = line.Dequeue();
            first.power--;
            queued = queued * 3 % 10007 + first.power;
            line.Enqueue(first);
            if (line.TryDequeue(out var second)) { second.Play(ticks); top.Push(second); }
        }
        if (top.Count > 1) { var card = top.Pop(); card.power %= 5; pile.Add(card); stacked = Sum(pile); }

        int key = Roll(5);
        if (byId.Remove(key, out var gone)) { gone.power++; gone.name += "g"; pile.Add(gone); }
        else if (pile.Count > 0) { byId[key] = pile[pile.Count - 1]; pile.RemoveAt(pile.Count - 1); }
        mapped = mapped * 3 % 10007 + byId.Count + Sum(pile);

        // All of them, those a test finds, and a list sorted and cut into its own place
        if (pile.Count > 3) { deck.AddRange(pile); pile.Clear(); }
        if (ticks % 11 == 5) { spare = pile.ToList(); pile.Clear(); }
        if (ticks % 11 == 8) { pile.AddRange(spare); spare = new List<Card>(); }
        if (hand.Count > 1) { hand.Add(hand[0]); hand.RemoveAt(0); }
        if (ticks % 6 == 0) { deck.AddRange(hand.Where(c => c.power < 5)); hand.RemoveAll(c => c.power < 5); }
        deck = deck.OrderBy(c => c.power).ThenByDescending(c => c.id).ToList(); // expect: PCS0916
        var few = deck.Where(c => c.id % 7 != 3).ToList(); // expect: PCS0916
        deck = few;
        if (deck.Count > 9) deck = deck.Take(7).ToList(); // expect: PCS0916
        foreach (var card in deck) card.power = (card.power + 1) % 11;
        sorted = Sum(deck);
        all = (Sum(deck) + Sum(hand) * 3 + Sum(pile) * 5 + Sum(spare) + held.power) % 100003;
    }
}
