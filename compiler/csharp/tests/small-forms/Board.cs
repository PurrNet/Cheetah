using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Board : SimulatedIdentity
{
    public string said, joined, smaller;
    public int lower, middle, counted, same, sums, cut, kept, full, emptied, mapped, deep, woken;
    public List<Tool> tools = new List<Tool>();
    public List<Bag> bags = new List<Bag>();
    public Bag[] racks = new Bag[2];
    public Dictionary<int, Bag> byId = new Dictionary<int, Bag>();
    public Dictionary<int, List<List<int>>> rows = new Dictionary<int, List<List<int>>>();
    public Threat foe = new Threat();

    [On<Events.Spawned>]
    void OnSpawned()
    {
        Texts();
        Lists();
        Tools();
        Bags();
        Threats();
    }

    void Texts()
    {
        said = """Say "hi" twice""";
        joined = string.Join(", ", new[] { 1, 2, 3 });
        smaller = Bag.Smaller("pear", "fig");
        lower = Bag.Smaller(4, 3);
    }

    void Lists()
    {
        int[] all = { 1, 2, 3, 4 };
        int[] part = all[1..3];
        part[0]++;
        middle = all[1] * 1000 + part.Length * 100 + part[0] * 10 + part[1];
        counted = Bag.CountOf(new List<int> { 1, 2 });
        if (new[] { 3, 1, 4 }.SequenceEqual(new[] { lower, 1, 4 })) same++;
        sums = Sum(new[] { 1, 2 }) * 10 + Sum(new List<int> { 1, 2 });
        var unread = new List<int>();
        var unreadToo = new Dictionary<int, int>();
    }

    int Sum(int[] of) { int sum = 0; foreach (int one in of) sum += one; return sum; }
    int Sum(List<int> of) { int sum = 0; foreach (int one in of) sum += one * 2; return sum; }

    void Tools()
    {
        Tool tool = new Axe { edge = 1 };
        ((Axe)tool).Sharpen(2);
        cut = tool.Use();
        tools.Add(new Axe());
        foreach (var one in tools) ((Axe)one).Sharpen(2);
        kept = tools[0].Use();
    }

    // Each loop changes the list a struct holds, which is one list in C# whichever copy of the struct it is reached by
    void Bags()
    {
        bags.Add(new Bag { gems = new List<int> { 1 } });
        bags.Add(new Bag { gems = new List<int>() });
        foreach (var bag in bags) bag.gems.Add(7);
        full = bags[0].gems.Count * 100 + bags[1].gems.Count * 10 + bags[1].gems[0];
        racks[0] = new Bag { gems = new List<int> { 5, 6 } };
        racks[1] = new Bag { gems = new List<int> { 5 } };
        foreach (var rack in racks)
        {
            if (rack.gems.Count > 1) continue;
            rack.gems.Clear();
        }
        emptied = racks[0].gems.Count * 10 + racks[1].gems.Count;
        byId[4] = new Bag { gems = new List<int>() };
        foreach (var pair in byId) pair.Value.gems.Add(pair.Key);
        mapped = byId[4].gems[0];
        rows[1] = new List<List<int>> { new List<int>(), new List<int> { 3 } };
        foreach (var pair in rows)
            foreach (var row in pair.Value)
                row.Add(1);
        deep = rows[1][0].Count * 10 + rows[1][1].Count;
    }

    void Threats()
    {
        void Wake(Threat threat, int by) => threat.anger += by;
        void Again(Threat threat) { Wake(threat, 5); Wake(threat, 1); }
        Wake(foe, 50);
        Again(foe);
        woken = foe.anger;
    }
}
