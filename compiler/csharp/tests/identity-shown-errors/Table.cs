// What a simulated class holds as data in plain objects (a class of the game's, a collection of them) is state its
// author believes is the match's. A class the simulation can keep as a value (`Card`: numbers and bools) is the
// simulation's own state, and the lines that reach it are the simulation's: nothing is said of them here but what a
// value can't be. A class it cannot keep (`Stacked` holds itself, `Purse` has a C# event) stays plain C#'s: a line
// that reaches it would be a shown line, run as plain C# on each machine outside the simulation, and the state would
// silently be this machine's alone: refused, with why that class is no value and what to write. A collection of
// Unity's own objects, as the Inspector gives one, is read by a shown line, and not changed or handed on whole. And
// what plain C# answers is not said to be Unity's.
using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Card
{
    public int rank;
    public bool faceUp;
}

public class Stacked
{
    public int rank;
    public bool faceUp;
    public Stacked under;
}

public class Purse
{
    public int coins;
    public event Action Changed;
    public void Add(int count)
    {
        coins += count;
        Changed?.Invoke();
    }
}

public struct Dealt : IEvent
{
    public int count;
}

public partial class Table : SimulatedIdentity
{
    public int dealt;
    public List<Stacked> drawPile = new List<Stacked>();
    public Queue<Stacked> discards = new Queue<Stacked>();
    public Dictionary<int, Stacked> byRank = new Dictionary<int, Stacked>();
    public Stacked[] hand;
    public Purse purse = new Purse();
    // The same shapes of a class the simulation keeps as a value
    public List<Card> kept = new List<Card>();
    public Dictionary<int, Card> keptByRank = new Dictionary<int, Card>();
    public Card[] keptHand;
    public AudioSource source;
    public AudioClip[] clips;
    public List<Renderer> seats;
    public Board board; // expect: PCS0910

    [On<Dealt>]
    void OnDealt(Dealt e)
    {
        dealt += e.count;
        Decks.Shuffle(drawPile); // expect: PCS0547
        drawPile.Add(new Stacked()); // expect: PCS0547
        var top = drawPile[0]; // expect: PCS0547
        discards.Enqueue(null); // expect: PCS0547
        byRank[3] = null; // expect: PCS0547
        hand[0].faceUp = true; // expect: PCS0547
        purse.Add(e.count); // expect: PCS0547
        this.purse.coins = 3; // expect: PCS0547
        // Read in a line that shows something else: the same
        board.Show(drawPile.Count); // expect: PCS0547
        if (drawPile.Count == 0) // expect: PCS0547
            dealt = 0;
        // A collection of Unity's objects is changed, or handed on whole
        seats.Add(null); // expect: PCS0547
        seats[0] = null; // expect: PCS0547
        clips[1] = null; // expect: PCS0547
        Board.Sort(seats); // expect: PCS0547
        var all = seats; // expect: PCS0547
        // What plain C# answers is this machine's too, and is said to be plain C#'s
        dealt = board.shown; // expect: PCS0542
        if (board.busy)
            return; // expect: PCS0542
        dealt += 1;
    }

    // A class the simulation keeps as a value is the class's own state: these lines are the simulation's
    [On<Dealt>]
    void OnKept(Dealt e)
    {
        Decks.Cut(kept);
        kept.Add(new Card());
        var first = kept[0];
        keptHand[0].faceUp = true;
        if (kept.Count == 0)
            dealt = first.rank;
        // ...and what is said of them is what a value can't be: there is no `null` of one
        keptByRank[3] = null; // expect: PCS0535
        // ...and a View is handed the numbers it reads, not a list whole
        View(() => source.pitch = kept.Count); // expect: PCS0544
    }
}

public static class Decks
{
    public static void Shuffle(List<Stacked> cards) { }
    public static void Cut(List<Card> cards) { }
}

public class Board : MonoBehaviour
{
    public bool busy;
    public int shown;
    public void Show(int count) => shown = count;
    public static void Sort(List<Renderer> all) { }
}
