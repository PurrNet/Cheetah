using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp = 20;
    public List<int> hits = new List<int>();

    public bool Alive() { return this.hp > 0; }
    public void Hurt(int amount) { this.hp -= amount; if (!this.Alive()) this.Rise(); this.Note(amount); }
    void Rise() { this.hp = 20 + this.id % 4; }
    void Note(int amount) { hits.Add(amount); if (hits.Count > 3) hits.RemoveAt(0); }
}

[Serializable]
public class Squad
{
    public List<Unit> men = new List<Unit>();
}

public struct Pair
{
    public int a;
    public int b;
    public int Sum() { return this.a + this.b; }
    public int Twice() { return this.Sum() * 2; }
}

// Lists handed to methods that change what is in them, by a loop, a search, a call; and parameters typed as the
// interfaces C# has for a list
public class Barracks : SimulatedIdentity
{
    List<Unit> units = new List<Unit>();
    Unit[] guards = { new Unit { id = 50 }, new Unit { id = 51 } };
    Squad squad = new Squad();
    Dictionary<int, Unit> byId = new Dictionary<int, Unit>();
    List<int> marks = new List<int>();
    HashSet<int> seen = new HashSet<int>();
    int[] scores = new int[4];
    Pair pair;
    public int ticks;
    public int read;
    public int sum;

    // ---- Changed through a parameter ----

    void DamageAll(List<Unit> all, int amount) { foreach (var unit in all) unit.hp -= amount; }
    void HurtAll(List<Unit> all) { foreach (var unit in all) unit.Hurt(unit.id % 3); }
    void HandAll(List<Unit> all) { foreach (var unit in all) Poke(unit); }
    void Poke(Unit unit) { unit.hp += 1; }
    void Weakest(List<Unit> all)
    {
        Unit weak = null;
        foreach (var unit in all) if (weak == null || unit.hp < weak.hp) weak = unit;
        if (weak != null) weak.hp += 3;
        var strong = all.Find(u => u.hp > 18);
        if (strong != null) strong.hp -= 4;
        foreach (var unit in all.Where(u => u.id % 2 == 0)) unit.hp++;
    }
    void Guard(Unit[] all) { foreach (var unit in all) unit.Hurt(2); }
    void Values(Dictionary<int, Unit> all) { foreach (var unit in all.Values) unit.hp -= 1; if (all.TryGetValue(2, out var two)) two.hp += 2; }
    void On(List<Unit> all) { DamageAll(all, 1); }
    void Fill(List<int> into) { into.Add(ticks); if (into.Count > 5) into.RemoveAt(0); }

    // ---- Typed as an interface ----

    int Total(IReadOnlyList<int> xs) { int t = 0; for (int i = 0; i < xs.Count; i++) t += xs[i] * (i + 1); return t; }
    int Spread(IReadOnlyList<int> xs) { int t = xs.Count; foreach (int x in xs) t = t * 3 % 1009 + x; return t; }
    int Most(IEnumerable<int> xs) { return xs.Any() ? xs.Max() + xs.Count() : 0; }
    int Again(IEnumerable<int> xs) { return Most(xs); }
    bool Has(ICollection<int> xs, int x) { return xs.Contains(x) && xs.Count > 2; }
    void Push(IList<int> xs, int x) { xs.Add(x); if (xs.Count > 4) xs.RemoveAt(0); xs[0] = xs[0] + 1; }
    void Soothe(IEnumerable<Unit> all) { foreach (var unit in all) if (unit.hp < 6) unit.hp += 9; }
    int Prices(IReadOnlyDictionary<int, Unit> all) { return all.TryGetValue(1, out var one) ? one.hp + all.Count : all.Count; }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (ticks % 2 == 1 && units.Count < 5) units.Add(new Unit { id = ticks });
        if (ticks % 7 == 3) { byId[ticks % 4] = new Unit { id = ticks }; }
        if (squad.men.Count < 2) squad.men.Add(new Unit { id = ticks });
        seen.Add(ticks % 11);
        scores[ticks % 4] = ticks;
        pair.a = ticks; pair.b++;

        DamageAll(units, ticks % 3);
        HurtAll(units);
        HandAll(units);
        Weakest(units);
        On(squad.men);
        HurtAll(squad.men);
        Guard(guards);
        Values(byId);
        Fill(marks);

        Push(marks, ticks % 5);
        Soothe(units);
        IReadOnlyList<int> hits = units[0].hits;
        read = (read * 5 + Total(units[0].hits) + Spread(scores) + Again(marks) + (Has(seen, 3) ? 1 : 0) + hits.Count + hits[0] + pair.Twice() + Prices(byId)) % 100003;

        sum = 0;
        foreach (var unit in units) sum = (sum * 7 + unit.hp * 3 + unit.hits.Count) % 100003;
        foreach (var unit in guards) sum = (sum * 7 + unit.hp) % 100003;
        foreach (var unit in squad.men) sum = (sum * 7 + unit.hp) % 100003;
        for (int i = 0; i < 4; i++) if (byId.TryGetValue(i, out var one)) sum = (sum * 7 + one.hp) % 100003;
        foreach (int x in marks) sum = (sum * 7 + x) % 100003;
    }
}
