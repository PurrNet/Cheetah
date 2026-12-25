using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Pile
{
    public int kind, amount;
    public List<int> notes = new List<int>();
    public const int Most = 20;

    public Pile(int kind, int amount) { this.kind = kind; this.amount = amount; }

    public bool Full => amount >= Most;
}

// Loops that change what they go through, a dictionary's entries with their type written, and get-or-add on one line
public class Bag : SimulatedIdentity
{
    [SerializeField] List<Pile> piles = new List<Pile>();
    Pile[] fixedPiles = { new Pile(0, 1), new Pile(1, 2), new Pile(2, 3) };
    readonly Dictionary<int, List<int>> byKind = new Dictionary<int, List<int>>();
    readonly Dictionary<int, int> counts = new Dictionary<int, int>();
    public int ticks, left, asked, total, hash, entries, sizes, noted, arrayed, stopped, nested, reversed;

    [Simulate]
    void Tick()
    {
        ticks++;
        left = Put(ticks % 3, 5 + ticks % 7);
        foreach (var pile in piles.Where(p => p.amount > 3).Where(p => p.kind != 1))
        {
            if (pile.amount == 7) continue;
            pile.amount--;
            pile.notes.Add(ticks);
            if (pile.notes.Count > 4) pile.notes.Clear();
        }
        foreach (var pile in fixedPiles.Where(p => p.amount < 1000)) pile.amount += pile.kind + 1;
        foreach (Pile pile in this.piles.Where(p => Asked(p)))
        {
            if (pile.kind == 2) { stopped++; break; }
            pile.amount++;
        }
        foreach (var pile in piles.Where(p => p.kind == 0))
            foreach (var other in fixedPiles.Where(o => o.amount % 2 == 0))
            {
                other.amount++;
                pile.amount += other.amount % 2;
                nested++;
            }
        if (piles.Count > 9) piles.RemoveRange(0, 5);

        byKind.Clear();
        for (int i = 0; i < piles.Count; i++)
        {
            if (!byKind.TryGetValue(piles[i].kind, out var list)) byKind[piles[i].kind] = list = new List<int>();
            list.Add(i);
        }
        for (int i = 0; i < piles.Count; i++)
        {
            int half = piles[i].amount / 2;
            if (!byKind.TryGetValue(half, out List<int> halves))
            {
                halves = byKind[half] = new List<int> { 100 };
                reversed++;
            }
            halves.Add(i * 3);
            counts[half] = counts.TryGetValue(half, out int had) ? had + 1 : 1;
        }
        entries = sizes = 0;
        foreach (KeyValuePair<int, List<int>> pair in byKind)
        {
            entries += pair.Key * 31 + pair.Value.Count;
            sizes += pair.Value.Sum();
        }
        foreach (KeyValuePair<int, int> pair in counts.Where(p => p.Key > 2)) entries = entries * 7 + pair.Value;
        total = piles.Sum(p => p.amount);
        noted = piles.Sum(p => p.notes.Count);
        arrayed = fixedPiles.Sum(p => p.amount);
        hash = hash * 31 + total + entries;
    }

    bool Asked(Pile p)
    {
        asked++;
        return p.amount % 2 == 1;
    }

    int Put(int kind, int amount)
    {
        foreach (var pile in piles.Where(p => p.kind == kind && !p.Full))
        {
            int take = Mathf.Min(amount, Pile.Most - pile.amount);
            pile.amount += take;
            amount -= take;
            if (amount == 0) return 0;
        }
        piles.Add(new Pile(kind, amount));
        return amount;
    }
}
