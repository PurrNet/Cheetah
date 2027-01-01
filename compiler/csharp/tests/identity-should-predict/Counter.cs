using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;

public struct Stats
{
    public int hp;
    public void Heal() { hp++; }
    public int Twice => hp * 2;
}

// What is the method's own it can change: a local, a copy, its own parameter, a new list
public class Counter : SimulatedIdentity
{
    public PlayerID target;
    public int hp;
    public Vector3 home;
    public Stats stats;
    public int[] slots = new int[3];
    public List<int> items = new List<int>();

    [ShouldPredict]
    bool NewList(PlayerID player)
    {
        var mine = new List<int>();
        mine.Add(3);
        mine.AddRange(items);
        mine.Sort();
        return mine.Count > 1;
    }

    [ShouldPredict]
    bool Filled(PlayerID player)
    {
        var mine = new List<int>(items);
        Fill(mine);
        return mine[0] > 1;
    }

    [ShouldPredict]
    bool Raised(PlayerID player)
    {
        int h = hp;
        Raise(ref h);
        h++;
        return h > 3;
    }

    [ShouldPredict]
    bool Turned(PlayerID player)
    {
        var dir = home;
        dir.Normalize();
        dir.x = 0;
        return dir.y > 0;
    }

    [ShouldPredict]
    bool Healed(PlayerID player)
    {
        var copy = stats;
        copy.Heal();
        return copy.Twice > 3;
    }

    [ShouldPredict]
    bool Sorted(PlayerID player)
    {
        var copy = slots.ToArray(); // expect: PCS0916
        Array.Sort(copy);
        copy[0] = 2;
        return copy[1] > 1;
    }

    [ShouldPredict]
    bool Halved(PlayerID player)
    {
        Half(hp, out int half);
        return half > 1;
    }

    [ShouldPredict]
    bool Given(PlayerID player)
    {
        player = target;
        return player != default;
    }

    [ShouldPredict]
    bool Swapped(PlayerID player)
    {
        (int a, int b) = (hp, 3);
        (a, b) = (b, a);
        return a > b;
    }

    [ShouldPredict]
    bool Counted(PlayerID player)
    {
        var map = new Dictionary<int, int>();
        foreach (var i in items)
        {
            map.TryGetValue(i, out int n);
            map[i] = n + 1;
        }
        return map.Count > 2;
    }

    static void Fill(List<int> into) { into.Add(1); }
    static void Raise(ref int of) { of++; }
    static void Half(int of, out int half) { half = of / 2; }
}
