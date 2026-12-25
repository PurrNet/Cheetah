using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Pools : SimulatedIdentity
{
    HashSet<int> owned = new HashSet<int>();
    HashSet<int> other = new HashSet<int>();
    List<int> values = new List<int>();
    int[] fixedValues = { 3, 1, 4, 1, 5, 9 };
    public int ticks;
    public int state;
    public int withSet;
    public int withList;
    public int shared;
    public int places;
    public int past;

    int Roll(int below)
    {
        state = (state * 1103 + 12345) % 65536;
        return state / 7 % below;
    }

    List<int> Made(int count)
    {
        var made = new List<int>();
        for (int i = 0; i < count; i++) made.Add(i % 20);
        return made;
    }

    static int Bits(bool a, bool b, bool c, bool d, bool e) => (a ? 1 : 0) + (b ? 2 : 0) + (c ? 4 : 0) + (d ? 8 : 0) + (e ? 16 : 0);

    [Simulate]
    void Tick()
    {
        ticks++;
        // Short lists and long ones, keys met twice, sets with the same keys, fewer and more
        int size = ticks % 4 == 0 ? 40 : ticks % 4 * 7;
        owned.Clear();
        other.Clear();
        values.Clear();
        for (int i = 0; i < size; i++) owned.Add(i % 25);
        for (int i = size - 1; i >= 0; i--) other.Add(i % 25);
        for (int i = 0; i < size; i++) values.Add(i * 3 % 25);
        int turn = Roll(5);
        if (turn == 1) other.Add(90);
        if (turn == 2) other.Remove(3);
        if (turn == 3) { other.Remove(1); other.Add(91); }
        turn = Roll(4);
        if (turn == 1) values.Add(92);
        if (turn == 2) values.RemoveAt(0);
        if (turn == 3) owned.Add(93);

        withSet = (withSet * 37 + Bits(owned.SetEquals(other), owned.IsSubsetOf(other), owned.IsSupersetOf(other), owned.IsProperSubsetOf(other), owned.IsProperSupersetOf(other))) % 100003;
        withList = (withList * 37 + Bits(owned.SetEquals(values), owned.IsSubsetOf(values), owned.IsSupersetOf(values), owned.IsProperSubsetOf(values), owned.IsProperSupersetOf(values))) % 100003;
        withList = (withList * 3 + (owned.SetEquals(Made(size)) ? 1 : 0) + (other.IsProperSubsetOf(Made(30)) ? 2 : 0)) % 100003;

        for (int i = 0; i < 3; i++) values.Remove(Roll(25));
        other.IntersectWith(values);
        owned.IntersectWith(fixedValues);
        foreach (var key in other) shared = (shared * 7 + key) % 100003;
        foreach (var key in owned) shared = (shared * 7 + key) % 100003;

        int at = Roll(size + 4) - 2;
        places = (places * 5 + values.ElementAtOrDefault(at) + values.ElementAtOrDefault(2) + fixedValues.ElementAtOrDefault(at)) % 100003;

        past = (past * 5 + values.Skip(at).Sum() + values.Skip(5).Count(v => v > 6) + fixedValues.Skip(at).Take(2).Sum() + values.Skip(ticks % 6).FirstOrDefault(v => v % 2 == 0)) % 100003;
        foreach (var v in values.Skip(at).Where(v => v != 4)) past = (past * 3 + v) % 100003;
        foreach (var v in fixedValues.Skip(ticks % 7 - 1)) past = (past * 3 + v) % 100003;
        var rest = values.Skip(2).Select(v => v * 2).ToList(); // expect: PCS0916
        past += rest.Count;
        // (One changed while it is gone through is counted along, as C# would)
        foreach (var v in values.Skip(1).Take(3).ToList()) values.Remove(v); // expect: PCS0916
        past += values.Count;
    }
}
