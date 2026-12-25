using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public struct Line { public int count; }

[Serializable]
public class Upgrade { public int level; }

// Code kept in fields that is handed lists and the game's data: what a method or a lambda kept there changes of them is
// changed for the caller, as in C#
public class Board : SimulatedIdentity
{
    public List<Line> lines = new List<Line>();
    public Upgrade upgrade = new Upgrade();
    public Func<List<Line>, int> total;
    public Func<List<Line>, int> take;
    public Action<List<Line>> fill;
    public Action<Upgrade> raise;
    public int sum, taken, after, forwarded;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned()
    {
        total = of => of.Sum(line => line.count);
        take = Take;
        fill = of => of.Add(new Line { count = 3 });
        raise = given => given.level += 2;
    }

    int Take(List<Line> of)
    {
        int last = of[of.Count - 1].count;
        of.RemoveAt(of.Count - 1);
        return last;
    }

    // Two lines of 3 more each tick, and one taken: 3 more in all
    [Simulate]
    void Tick()
    {
        fill(lines);
        Use(fill, lines);
        sum = total(lines);
        taken += take(lines);
        after = total(lines);
        raise(upgrade);
    }

    void Use(Action<List<Line>> with, List<Line> of)
    {
        with(of);
        forwarded = of.Count;
    }
}
