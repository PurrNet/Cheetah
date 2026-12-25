using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Foe
{
    public int id, hp;
    public string name = "";
    public List<int> hits = new List<int>();

    public void Hit(int by) { hp -= by; hits.Add(by); }
}

// A chain of a list's own elements, kept in a list or an array, whose elements are changed: C# changes the list's
public class Ranks : SimulatedIdentity
{
    List<Foe> foes = new List<Foe>();
    Foe[] row = { new Foe { id = 1, hp = 5, name = "a" }, new Foe { id = 2, hp = 3, name = "b" }, new Foe { id = 3, hp = 9, name = "c" } };
    public int ticks, state, top, byIndex, looped, reversed, sorted, whole, chained, each, stale, all;

    int Sum() { int sum = 0; foreach (var foe in foes) sum = sum * 3 + foe.hp + foe.hits.Count * 7 + foe.name.Length; return sum; }

    [Simulate]
    void Tick()
    {
        ticks++;
        state = (state * 1103 + 12345) % 65536;
        if (foes.Count < 8) foes.Add(new Foe { id = ticks, hp = state % 23, name = state % 2 == 0 ? "even" : "odd" });

        var strongest = foes.OrderByDescending(f => f.hp).ThenBy(f => f.id).Take(2).ToList(); // expect: PCS0916
        foreach (var foe in strongest) foe.hp -= 3;
        foreach (Foe foe in strongest) { if (foe.hp > 12) continue; foe.Hit(1); foe.name += "!"; }
        top = top * 3 + strongest.Count + strongest.Sum(f => f.hp);

        List<Foe> odd = foes.Where(f => f.id % 2 == 1).ToList(); // expect: PCS0916
        odd[0].hp++;
        var last = odd[odd.Count - 1];
        last.hp += 2;
        last.hits.Add(ticks);
        byIndex = Sum();

        foreach (var foe in foes.OrderBy(f => f.hp).Skip(1)) // expect: PCS0916
        {
            if (foe.hp > 15) break;
            foe.hp += foe.id % 3;
            looped = looped * 3 + foe.id;
        }

        Foe[] back = row.Reverse().ToArray(); // expect: PCS0916
        back[0].hp++;
        foreach (var foe in back) { foe.hp = (foe.hp * 5 + 1) % 31; reversed = reversed * 3 + foe.id; }
        reversed += back.Length + row[2].hp;

        var weak = foes.FindAll(f => f.hp < 14); // expect: PCS0916
        weak.Sort((a, b) => a.hp != b.hp ? a.hp - b.hp : b.id - a.id);
        if (weak.Count > 0) weak[0].hp += 4;
        weak.RemoveAll(f => f.hp % 2 == 0);
        weak.ForEach(f => f.hp++);
        sorted = sorted * 3 + weak.Count + (weak.Any(f => f.hp > 9) ? 1 : 0);

        var copy = new List<Foe>(foes); // expect: PCS0916
        copy.Reverse();
        copy[0].Hit(2);
        whole = Sum();

        var some = foes.Where(f => f.hp > 2).ToList(); // expect: PCS0916
        var fewer = some.Where(f => f.name != "odd").Skip(1).ToList(); // expect: PCS0916
        foreach (var foe in fewer.Where(f => f.id > 2)) foe.hp--;
        chained = chained * 3 + fewer.Count + some.Count(f => f.hp > 5) + fewer.Where(f => f.hp > 1).Select(f => f.id).Sum();

        foes.ForEach(f => { if (f.hp > 20) f.hp = 1; f.hp += 1; });
        each = Sum();

        // What the picked list reads after the stored one is changed is the change
        var first = foes.Take(1).ToList(); // expect: PCS0916
        foes[0].hp = ticks;
        stale = stale * 3 + first[0].hp;
        all = Sum();
    }
}
