using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

[Serializable]
public class Unit
{
    public int id;
    public int hp = 20;
    public int rage;
    public List<int> hits = new List<int>();

    public void Note(int amount) { hits.Add(amount); if (hits.Count > 4) hits.RemoveAt(0); }
}

// Methods of the class itself that change the object they are handed, an element of its lists or its own, and hand it
// on, with what the class counts beside
public class Squads : SimulatedIdentity
{
    List<Unit> units = new List<Unit>();
    Unit[] guards = { new Unit { id = 50 }, new Unit { id = 51 } };
    Unit boss = new Unit { id = 99, hp = 200 };
    public int ticks;
    public int dealt;
    public int turn;
    public int healed;
    public int seen;
    public int sum;

    bool Raging => ticks % 5 > 2;
    int Alive => units.Count + guards.Length;

    void Hit(Unit unit, int amount)
    {
        if (Raging) amount++;
        Hurt(unit, amount);
        unit.rage += Alive;
    }

    void Hurt(Unit unit, int amount)
    {
        unit.hp -= amount;
        unit.Note(amount);
        dealt += amount;
        if (unit.hp < 0) Revive(unit);
    }

    void Revive(Unit unit)
    {
        unit.hp = 20 + Bonus(unit);
        healed++;
    }

    int Bonus(Unit unit) => unit.id % 3 + turn % 2;

    void Pass(Unit unit)
    {
        turn++;
        unit.rage = unit.rage % 50 + turn % 4;
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (units.Count < 6) units.Add(new Unit { id = ticks });

        Hit(units[0], 3);
        Hit(units[ticks % units.Count], ticks % 4);
        Hit(guards[ticks % 2], 2);
        Hit(boss, 5);
        foreach (var unit in units) Hurt(unit, unit.id % 3);
        for (int i = 0; i < guards.Length; i++) Pass(guards[i]);
        var weak = units.Find(u => u.hp < 9);
        if (weak != null) Hit(weak, 1);
        Pass(units[units.Count - 1]);

        seen = (seen * 5 + units[0].hits.Count + units[0].hits[0]) % 10007;
        sum = boss.hp + boss.rage;
        foreach (var unit in units) sum = (sum * 7 + unit.hp * 3 + unit.rage + unit.hits.Count) % 100003;
        foreach (var guard in guards) sum = (sum * 7 + guard.hp * 3 + guard.rage) % 100003;
    }
}
