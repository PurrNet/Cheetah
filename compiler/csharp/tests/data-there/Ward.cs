using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp = 20;
    public int rage;

    public void Calm() { rage /= 2; }
}

// Methods that test the object they are handed for null, given fields, elements, searches, a dictionary's values, `null`
// and what they were handed themselves
public class Ward : SimulatedIdentity
{
    List<Unit> units = new List<Unit>();
    Unit[] guards = { new Unit { id = 50 }, new Unit { id = 51 } };
    Unit boss = new Unit { id = 99, hp = 200 };
    Dictionary<int, Unit> byId = new Dictionary<int, Unit>();
    public int ticks;
    public int missed;
    public int read;
    public int kept;
    public int sum;

    void Hit(Unit unit, int amount)
    {
        if (unit == null) { missed++; return; }
        unit.hp -= amount;
        if (unit.hp < 0) unit.hp = 20 + unit.id % 3;
    }

    // Handed on: told by what it was told
    void Twice(Unit unit)
    {
        Hit(unit, 1);
        Hit(unit, 2);
        if (unit != null) unit.rage++;
    }

    // Always handed one
    int Sure(Unit unit)
    {
        if (unit is null) return -1000;
        return unit.hp + unit.rage;
    }

    int HpOf(Unit unit) => unit != null ? unit.hp : -7;
    int RageOf(Unit unit) => unit?.rage ?? 13;
    bool Strong(Unit unit) => unit?.hp > 12;
    bool Weak(Unit unit) => unit is { hp: < 9 };
    int Between(Unit first, int by, Unit second) => (first == null ? 1 : first.hp) * by + (second is not null ? second.hp : 2);
    void Soothe(Unit unit) { unit?.Calm(); }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (ticks % 3 == 1 && units.Count < 6) units.Add(new Unit { id = ticks });
        if (ticks % 9 == 5) byId[ticks % 4] = new Unit { id = ticks };

        // Ones that are there
        Hit(boss, 5);
        Hit(units[ticks % units.Count], 2);
        foreach (var unit in units) Hit(unit, unit.id % 2);
        foreach (var guard in guards) Hit(guard, 1);
        Hit(guards[ticks % 2], 1);
        read = Sure(boss) + Sure(units[0]);

        // Ones that may not be
        var hurt = units.Find(u => u.hp < 11);
        Hit(hurt, 3);
        Twice(hurt);
        Hit(units.FirstOrDefault(u => u.id == ticks - 3), 4);
        Hit(null, 9);
        Hit(ticks % 4 == 0 ? units[0] : null, 1);
        if (byId.TryGetValue(ticks % 4, out var stored)) Hit(stored, 2);
        Hit(byId.GetValueOrDefault(ticks % 5), 1);
        Twice(byId.GetValueOrDefault(3));
        Soothe(hurt);
        Unit best = null;
        foreach (var unit in units) if (unit.hp > 15 && (best == null || unit.hp > best.hp)) best = unit;
        Hit(best, 2);

        read = (read * 5 + HpOf(best) + RageOf(best) * 3 + HpOf(null) + HpOf(units.Find(u => u.hp == 18))) % 100003;
        read = (read * 5 + (Strong(best) ? 1 : 0) + (Weak(hurt) ? 2 : 0) + (Strong(null) ? 4 : 0) + Between(best, 3, hurt) + Between(second: boss, by: 2, first: hurt)) % 100003;
        kept = byId.Count;
        sum = boss.hp + boss.rage;
        foreach (var unit in units) sum = (sum * 7 + unit.hp * 3 + unit.rage) % 100003;
        foreach (var guard in guards) sum = (sum * 7 + guard.hp * 3 + guard.rage) % 100003;
        for (int i = 0; i < 5; i++) if (byId.TryGetValue(i, out var one)) sum = (sum * 7 + one.hp * 3 + one.rage) % 100003;
    }
}
