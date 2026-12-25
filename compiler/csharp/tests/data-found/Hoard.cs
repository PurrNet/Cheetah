using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Drop
{
    public int id, weight;
    public float worth;
    public List<int> marks = new List<int>();

    public Drop(int id, int weight, float worth) { this.id = id; this.weight = weight; this.worth = worth; }

    public bool Heavy => weight > 12;

    public void Mark(int mark) { marks.Add(mark); weight--; }
}

// An element looked for and changed: the loop that keeps the best, `null` for none, and LINQ's and the list's own searches
public class Hoard : SimulatedIdentity
{
    List<Drop> drops = new List<Drop>();
    Drop[] fixedDrops = { new Drop(1, 4, 0.5f), new Drop(2, 9, 0.25f), new Drop(3, 9, 0.75f) };
    public int ticks, best, bestAt, last, none, found, foundLast, sorted, sortedDown, least, most, removed, swapped, picked, fixedBest, marks, total, others, next, state;
    public float worth;

    [Simulate]
    void Tick()
    {
        ticks++;
        state = (state * 1103 + 12345) % 65536;
        if (drops.Count < 9) drops.Add(new Drop(ticks, 3 + state % 17, state % 100 * 0.25f));

        Drop heavy = null;
        foreach (var drop in drops)
            if (heavy == null || drop.weight > heavy.weight) heavy = drop;
        best = heavy.id;
        bestAt = drops.IndexOf(heavy);
        heavy.weight -= 2;
        heavy.Mark(ticks);

        Drop late = null;
        for (int i = 0; i < drops.Count; i++)
        {
            if (drops[i].Heavy) late = drops[i];
        }
        if (late != null) { last = last * 3 + late.id; late.worth += 0.5f; }
        else none++;

        var light = drops.Find(d => d.weight < 5);
        if (light == null) found = found * 3 + 1;
        else { found = found * 3 + light.id; light.weight++; }

        Drop lightLast = drops.LastOrDefault(d => d.weight % 3 == 0 && d.marks.Count(m => m % 2 == 0) < 3);
        if (lightLast is not null) foundLast = foundLast * 3 + lightLast.id;

        var cheap = drops.Where(d => d.weight > 4).OrderBy(d => d.weight).ThenByDescending(d => d.worth).FirstOrDefault();
        sorted = sorted * 3 + (cheap == null ? 7 : cheap.id);
        var dear = drops.OrderByDescending(d => d.weight % 4).LastOrDefault();
        if (dear != null) { sortedDown = sortedDown * 3 + dear.id; dear.marks.Add(1); }
        least = least * 3 + drops.MinBy(d => d.worth).id;
        Drop rich = drops.MaxBy(d => d.worth);
        most = most * 3 + rich.id;
        rich.worth *= 0.5f;

        foreach (var other in drops)
        {
            if (other == rich) continue;
            others += other.weight;
            if (other != cheap) others++;
        }

        Drop first = null, second = null;
        first = drops[0];
        second = drops[^1];
        if (first.weight < second.weight) { var kept = first; swapped += kept.id; first = second; }
        swapped = swapped * 3 + first.id;

        Drop chosen = ticks % 4 == 0 ? null : ticks % 2 == 0 ? drops[state % drops.Count] : heavy;
        if (chosen != null) { picked = picked * 3 + chosen.weight; chosen.worth += 1f; }

        Drop held = null;
        foreach (var drop in fixedDrops)
        {
            if (drop.weight % 2 == ticks % 2 && (held == null || drop.worth < held.worth)) held = drop;
        }
        if (held != null) { held.weight += 3; fixedBest = fixedBest * 3 + held.id; }

        Drop step = drops.FirstOrDefault(d => d.id > 2);
        for (int i = 0; i < 3 && step != null; i++)
        {
            next = next * 3 + step.id;
            step = drops.Find(d => d.id > step.id);
        }

        if (drops.Count == 9)
        {
            var gone = drops.OrderBy(d => d.weight).First();
            removed = removed * 3 + gone.id;
            drops.Remove(gone);
        }
        total = drops.Sum(d => d.weight);
        marks = 0;
        foreach (var d in drops) foreach (int m in d.marks) marks = marks * 3 + m;
        worth = drops.Sum(d => d.worth);
    }
}
