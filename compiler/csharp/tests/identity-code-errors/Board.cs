using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// A class of the game's data that keeps code in a collection
[Serializable]
public class Route
{
    public int stops;
    public List<Action> next;
}

// Code kept in collections, beside the collections of Unity's objects and of simulated classes the simulation keeps as
// lists of entities (which are built)
public class Board : SimulatedIdentity
{
    public List<GameObject> pieces = new List<GameObject>();
    public List<Board> boards = new List<Board>();
    public List<Action> moves = new List<Action>(); // expect: PCS0583
    public Dictionary<int, Action> byKey = new Dictionary<int, Action>(); // expect: PCS0583
    public Action[] slots; // expect: PCS0583
    public Route route = new Route();
    public int count;

    [Simulate] public void OnTick()
    {
        count = pieces.Count + boards.Count;
        moves.Add(Step); // expect: PCS0583
        byKey[1] = Step; // expect: PCS0583
        slots[0] = Step; // expect: PCS0583
        count += route.stops; // expect: PCS0547
        Run(new List<Action>());
        count += Many().Count;
        if (count > 100) Step();
    }

    void Step() { count += 1; }
    void Run(List<Action> these) { count += these.Count; } // expect: PCS0583
    // A method handed to a generic one: one call of the group's switch has one set of types
    static T Best<T>(List<T> items, Func<T, int> score) where T : struct // expect: PCS0583
    {
        T best = default;
        int most = int.MinValue;
        foreach (var item in items)
        {
            int s = score(item);
            if (s <= most) continue;
            most = s;
            best = item;
        }
        return best;
    }

    [Simulate] void Choose() { count += Best(new List<int> { 4, 9 }, v => v % 7); }

    List<Func<int>> Many() => new List<Func<int>>(); // expect: PCS0583
}
