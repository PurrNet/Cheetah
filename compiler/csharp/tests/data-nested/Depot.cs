using System.Collections.Generic;
using PurrNet.Cheetah;

// The same in a dictionary's values, an array's elements, and a struct a list gives: C# hands out a copy of the struct,
// but the list in the copy is the list.
public struct Crate
{
    public int weight;
    public List<int> parts;
}

public class Depot : SimulatedIdentity
{
    public int ticks;
    public int sum;
    public Dictionary<int, Squad> byId = new Dictionary<int, Squad>();
    public Squad[] pair = new Squad[2] { new Squad(), new Squad() };
    public List<Crate> crates = new List<Crate>();
    public List<List<Unit>> rows = new List<List<Unit>>();

    void Fill()
    {
        for (int i = 0; i < 3; i++)
        {
            byId[i * 2] = new Squad { id = i };
            crates.Add(new Crate { weight = i, parts = new List<int> { i } });
            rows.Add(new List<Unit> { new Unit(), new Unit { hp = i } });
        }
    }

    [Simulate]
    void Run()
    {
        ticks++;
        if (ticks == 1) Fill();
        int key = ticks % 3 * 2;
        byId[key].men.Add(new Unit { hp = ticks }); // expect: PCS0918
        byId[key].men[0].hp += 2;
        byId[key].men[0].hits.Add(ticks);
        byId[key].gear.label += "k";
        if (byId[key].men.Count > 6) byId[key].men.Clear();
        foreach (var entry in byId)
            foreach (var unit in entry.Value.men)
                unit.hp--;
        foreach (var squad in byId.Values)
            if (squad.gear.label.Length > 5) squad.gear.label = "";

        pair[ticks % 2].men.Add(new Unit { hp = ticks * 2 });
        pair[ticks % 2].men[0].name = "a" + ticks;
        pair[1].gear.counts["n"] = ticks;
        if (pair[ticks % 2].men.Count > 5) pair[ticks % 2].men.RemoveAt(0);

        crates[ticks % 3].parts.Add(ticks);
        crates[ticks % 3].parts[0] += ticks;
        if (crates[ticks % 3].parts.Count > 5) crates[ticks % 3].parts.RemoveAt(1);

        rows[ticks % 3][1].hp += ticks;
        rows[ticks % 3][0].hits.Add(ticks);
        rows[ticks % 3][0].name = "r" + rows[0][1].hp;
        if (rows[ticks % 3][0].hits.Count > 4) rows[ticks % 3][0].hits.Clear();

        sum = 0;
        for (int i = 0; i < 6; i += 2)
        {
            sum = sum * 31 + byId[i].gear.label.Length;
            foreach (var unit in byId[i].men) sum = sum * 31 + unit.hp + unit.hits.Count;
        }
        foreach (var squad in pair)
            foreach (var unit in squad.men) sum = sum * 31 + unit.hp + unit.name.Length;
        foreach (var crate in crates)
            foreach (int part in crate.parts) sum = sum * 31 + part;
        foreach (var row in rows)
            foreach (var unit in row) sum = sum * 31 + unit.hp + unit.name.Length + unit.hits.Count;
    }
}
