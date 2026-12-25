using System.Collections.Generic;
using PurrNet.Cheetah;

public class Unit
{
    public int hp = 20;
    public string name = "u";
    public List<int> hits = new List<int>();

    public void Hurt(int by)
    {
        hp -= by;
        hits.Add(by);
    }
}

public class Gear
{
    public string label = "";
    public Dictionary<string, int> counts = new Dictionary<string, int>();
    public HashSet<int> seen = new HashSet<int>();
    public Queue<int> orders = new Queue<int>();
}

public class Squad
{
    public int id;
    public List<Unit> men = new List<Unit>();
    public Gear gear = new Gear();
}

// Lists of units in a list of squads: every line changes what C# changes, with nothing taken out of its list but where
// a unit's own method runs.
public class Army : SimulatedIdentity
{
    public int ticks;
    public int alive;
    public int sum;
    public int found;
    public int next;
    public int served;
    public List<Squad> squads = new List<Squad>();

    void Fill()
    {
        for (int i = 0; i < 4; i++)
        {
            var squad = new Squad { id = i };
            for (int k = 0; k < 3 + i; k++)
                squad.men.Add(new Unit { hp = 10 * k + i });
            squad.gear.counts["ammo"] = 5;
            squads.Add(squad);
        }
    }

    int Following()
    {
        next = (next + 1) % squads.Count;
        return next;
    }

    int Weight() => squads.Count * 2 + ticks % 3;

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks == 1) Fill();
        int at = ticks % squads.Count;

        // Every unit of every squad
        foreach (var squad in squads)
            foreach (var unit in squad.men)
                unit.hp--;
        foreach (var squad in squads)
        {
            foreach (var unit in squad.men)
            {
                if (unit.hp > 0) continue;
                unit.hp = 30 + squad.id;
                unit.name += "+";
                unit.hits.Clear();
            }
            squad.gear.label = "s" + squad.men.Count;
        }

        // By number, through a local, and by what the same lists hold
        squads[at].men[0].hp += squads[at].men.Count + squads[0].men[1].hp % 5;
        squads[at].men[squads[at].men.Count - 1].name = squads[0].men[0].name + at;
        squads[at].men[^1].hits.Add(ticks);
        squads[^1].men[^2].hp += squads[^(1 + at)].men[^1].hp % 3;
        var picked = squads[at];
        picked.men[1].hits.Add(picked.men.Count);
        picked.men[2].name = "p" + ticks % 10;
        picked.gear.counts["ammo"] += 2; // expect: PCS0918
        picked.gear.counts["t" + ticks % 3] = ticks;
        picked.gear.orders.Enqueue(ticks);

        // A call and a step in the number, each run once
        squads[Following()].men[0].hp += 3;
        squads[next].men[Weight() % 3].name = "w" + Weight();

        // Where it is tested, and only when the first test holds
        if (ticks % 2 == 0 && squads[at].gear.seen.Add(ticks % 12)) found++;
        if (squads[at].gear.orders.Count > 4) served += squads[at].gear.orders.Dequeue();
        if (squads[at].gear.seen.Count > 8) squads[at].gear.seen.Clear();

        // A list and a value given whole
        if (ticks % 9 == 0) squads[at].gear = new Gear { label = "new", counts = new Dictionary<string, int> { ["ammo"] = 1 } };
        if (ticks % 11 == 0) squads[at].men[0].hits = new List<int> { ticks, 1 };
        if (squads[at].men[0].name.Length > 12) squads[at].men[0].name = "u";

        // A unit's own method, and one it is handed to
        squads[at].men[1].Hurt(ticks % 4);
        Heal(squads[at].men[2], 2);

        // Units that come and go
        if (squads[at].men.Count < 8) squads[at].men.Add(new Unit { hp = ticks % 17 });
        if (ticks % 5 == 0) squads[at].men.RemoveAt(1);
        if (ticks % 7 == 0) squads[at].men.Insert(1, new Unit { hp = 4, name = "in" });
        foreach (var squad in squads)
            foreach (var unit in squad.men)
                if (unit.hits.Count > 6) unit.hits.RemoveAt(0);

        Count();
    }

    static void Heal(Unit unit, int by) => unit.hp += by;

    void Count()
    {
        alive = 0;
        sum = 0;
        foreach (var squad in squads)
        {
            sum = sum * 31 + squad.gear.label.Length + squad.gear.seen.Count * 3 + squad.gear.orders.Count * 5;
            sum = sum * 31 + (squad.gear.counts.TryGetValue("ammo", out int ammo) ? ammo : -1) + squad.gear.counts.Count;
            foreach (var unit in squad.men)
            {
                if (unit.hp > 0) alive++;
                sum = sum * 31 + unit.hp + unit.name.Length * 7;
                foreach (int hit in unit.hits) sum = sum * 31 + hit;
            }
        }
    }
}
