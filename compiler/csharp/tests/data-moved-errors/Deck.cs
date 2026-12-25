using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable] public class Card { public int id, power; }

// One object that would be in two places, or changed where it no longer is
public class Deck : SimulatedIdentity
{
    List<Card> deck = new List<Card>(), hand = new List<Card>();
    Queue<Card> line = new Queue<Card>();
    Dictionary<int, Card> byId = new Dictionary<int, Card>();
    Card held = new Card();
    int turn;

    [Simulate]
    void Twice()
    {
        var card = deck[0];
        deck.RemoveAt(0);
        hand.Add(card);
        held = card; // expect: PCS0534
    }

    [Simulate]
    void Kept()
    {
        hand.Add(deck[0]); // expect: PCS0534
        held = deck[1]; // expect: PCS0534
        hand.AddRange(deck); // expect: PCS0534
        deck[2] = deck[deck.Count - 1]; // expect: PCS0534
        (deck[0], hand[0]) = (hand[0], hand[0]); // expect: PCS0534 PCS0534
    }

    [Simulate]
    void Changed()
    {
        var card = deck[0];
        deck.Remove(card);
        if (turn > 3) deck.Insert(0, card);
        card.power++; // expect: PCS0534
    }

    [Simulate]
    void Looped()
    {
        foreach (var card in deck.ToList())
        {
            deck.Remove(card);
            hand.Add(card);
            card.power++; // expect: PCS0534
        }
        foreach (var card in deck.ToList()) // expect: PCS0536
        {
            deck.Remove(card);
            deck.Remove(deck[0]);
            card.power++;
        }
    }

    [Simulate]
    void Tested()
    {
        hand.AddRange(deck.Where(c => c.power > 1)); // expect: PCS0534
        deck.RemoveAll(c => c.power > 2);
    }

    [Simulate]
    void Peeked()
    {
        var card = line.Peek(); // expect: PCS0536
        byId[card.id] = card; // expect: PCS0534
    }

    // The one list by two names: C#'s `Clear` empties both
    [Simulate]
    void Emptied()
    {
        hand = deck; // expect: PCS0534
        deck.Clear();
    }

    // The store moves what the next line's number is of
    [Simulate]
    void Shifted()
    {
        hand.Insert(0, hand[3]); // expect: PCS0534
        hand.RemoveAt(3);
        hand.Add(hand[hand.Count - 2]); // expect: PCS0534
        hand.RemoveAt(hand.Count - 2);
        hand.Add(deck[hand.Count]); // expect: PCS0534
        deck.RemoveAt(hand.Count);
        held = deck[held.id]; // expect: PCS0534
        deck.RemoveAt(held.id);
        var card = deck[turn];
        turn++;
        hand.Add(card); // expect: PCS0534
        deck.RemoveAt(turn);
    }
}
