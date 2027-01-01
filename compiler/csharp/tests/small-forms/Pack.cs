using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

public partial class Pack : SimulatedIdentity
{
    public int ordered, passed, copied, grouped, zipped, lined, piled, nested, found, counted;
    public int needed, had, missing, twice, near, far, halved;
    public List<(int a, int b)> pairs = new List<(int a, int b)>();
    public Queue<(int a, int b)> line = new Queue<(int a, int b)>();
    public Stack<(int a, int b)> pile = new Stack<(int a, int b)>();
    public Dictionary<int, (int, int)> byId = new Dictionary<int, (int, int)>();
    public Dictionary<int, int> bag = new Dictionary<int, int>();
    public List<int> needs = new List<int>();
    public Pack friend, stranger;
    public Vector3? aim, goal;
    public int asked, named, parted, unnamed;
    public int loud, last, over;
    public int? best;
    public Side side;
    public enum Side { Left, Right }
    public struct Slot { public int count; public Vector3 at; }
    public Slot slot;

    [On<Events.Spawned>]
    void OnSpawned()
    {
        Pairs();
        Kept();
        Friends();
        Halves();
        Asked();
        Unheard();
    }

    int Next() { asked++; return asked; }
    static bool Odd(int v) => v is int k && k % 2 == 1;

    // `is` with a value's own type, which it always is: what it names is what the value was there, worked out once
    void Asked()
    {
        if (Next() is int first && first < 5) named += first;
        while (Next() is int z && z < 4) named += z * 10;
        if (asked is int k)
        {
            asked = 100;
            k++;
            named += k * 100;
        }
        if (!(asked is int h)) return;
        named += h * 1000;
        if (side is Side s && s == Side.Left) named += 1000000;
        named += needs.Count(x => needs.Count > 2 && x is int id && id > 1);
        if (Odd(3)) named += 10000000;

        slot.count = 3;
        slot.at = new Vector3(2, 5, 0);
        if (slot is Slot { count: 3 } held)
        {
            slot.count = 4;
            parted += held.count;
        }
        if (slot is { at: { x: > 1, y: var up } } && up > 4) parted += 10 * (int)up;
        if (slot.count is > 3 and var many) parted += many * 100;
        (int, int) pair = (7, 8);
        if (pair is (7, var second)) parted += second * 1000;
        if (transform.rotation is { w: > 0.5f }) parted += 10000;
        if (needs.Count(x => x > 1) is > 1 and < 3) parted += 20000;
        if (needs.Count(x => x > 1) is not (> 1 and < 3)) parted += 40000;

        if (asked is int && Next() is int) unnamed += asked;
        if (best is int) unnamed += 1000;
        best = 2;
        if (best is int && best is { } got) unnamed += got * 10000;
    }

    // Pairs taken apart in the loop's own head, from a query as from a list
    void Pairs()
    {
        pairs.Add((3, 1));
        pairs.Add((1, 2));
        pairs.Add((2, 3));
        foreach (var (a, b) in pairs.OrderBy(p => p.a)) ordered = ordered * 100 + a * 10 + b; // expect: PCS0916
        foreach (var (a, _) in pairs.Where(p => p.b > 1))
        {
            if (a == 1) continue;
            passed += a;
        }
        foreach (var (a, b) in pairs.ToList())
        {
            pairs.Add((a, b));
            copied++;
        }
        foreach (var (key, count) in pairs.GroupBy(p => p.a).Select(g => (g.Key, g.Count()))) grouped = grouped * 100 + key * 10 + count;
        foreach (var (a, b) in pairs.Zip(new[] { 7, 8 }, (p, q) => (p.a, q))) zipped += a * b;
        foreach (var (a, b) in pairs) line.Enqueue((b, a));
        foreach (var (a, b) in line)
        {
            pile.Push((a, b));
            if (b == 2) break;
        }
        foreach (var (a, b) in line) lined += a * b;
        foreach (var (a, b) in pile) piled = piled * 100 + a * 10 + b;
        byId[5] = (1, 2);
        foreach (var (id, (a, b)) in byId) nested += id * 100 + a * 10 + b;
        foreach (var (a, b) in byId.Values) nested += a + b;
        foreach (var (id, (a, b)) in byId.Where(p => p.Value.Item1 < 4)) nested += id * 1000 + a * 10 + b;
        foreach (var (a, b) in FindAll<Pack>().Select(p => (p.copied, p.piled))) found += a;
    }

    // What a dictionary keeps, asked inside a query
    void Kept()
    {
        bag[1] = 5;
        bag[2] = 1;
        needs.Add(1);
        needs.Add(2);
        needs.Add(3);
        counted = needs.Count(id => bag.GetValueOrDefault(id, 9) > 3);
        if (needs.All(id => bag.TryGetValue(id, out _))) needed++;
        if (needs.Any(id => bag.TryGetValue(id, out var has) && has >= 5)) needed += 10;
        had = needs.Where(id => bag.TryGetValue(id, out int has) && has >= 1).Sum(id => bag.TryGetValue(id, out int has) ? has : 100);
        foreach (int id in needs.Where(id => !bag.TryGetValue(id, out int has) || has < 2))
        {
            int has = id;
            missing = missing * 10 + has;
        }
        twice = needs.Count(id => int.TryParse(id.ToString(), out int read) && read > 1);
    }

    // What `?.` reads, compared where nothing may be there
    void Friends()
    {
        friend = this;
        if (friend?.transform == transform) near += 1; // expect: PCS0902
        if (friend?.friend == this) near += 10; // expect: PCS0902
        if (friend?.near == 11) near += 100; // expect: PCS0902
        if (stranger?.transform == transform) far += 1; // expect: PCS0902
        if (stranger?.friend != this) far += 10; // expect: PCS0902
        if (stranger?.near != 0) far += 100; // expect: PCS0902
        if (aim == transform.position) far += 1000;
        if (aim == goal) near += 1000;
        aim = transform.position;
        if (aim == transform.position) near += 10000;
        if (aim != goal) near += 100000;
    }

    partial void Seen(Board by);

    // Types written in two files
    void Halves()
    {
        Seen(GetComponent<Board>()); // Left out: a Pack needs no Board
        var purse = new Purse(40);
        purse.Pay(5);
        purse.Pay(10);
        purse.Skip();
        var sack = new Sack();
        sack.Fill(4);
        sack.Jolt();
        halved = purse.Worth * 100 + sack.weight * 10 + sack.shaken;
    }

    partial void Heard(int from);
    partial void Counted(int[] all);
    partial void Met(Pack one);
    partial void Moved(Transform at);

    public int Loud
    {
        get => loud;
        set
        {
            int was = loud;
            loud = value;
            Heard(was);
            Heard(loud++); // Left out with what it does
        }
    }

    int Give(out int one)
    {
        one = ++loud;
        return one;
    }

    (int, int) Both() => (++loud, 2);

    // What only a call that C# leaves out reads: each is a local in C#, however it gets its value
    void Unheard()
    {
        int big = needs.Find(id => id > 1), sum = needs.Sum();
        bool any = needs.Any(id => id > 5);
        Heard(any ? big : sum);
        int[] two = { 1, 2 };
        two[0] = loud;
        Counted(two);
        var (a, b) = (needs.Count, 2);
        Heard(a + b);
        var (e, f) = Both();
        Heard(e + f);
        if (Give(out int given) > 0) Heard(given);
        if (bag.TryGetValue(1, out var has)) { has++; Heard(has); }
        for (int i = 0, n = 5; i < 2; i++, Heard(n)) n--;
        for (int i = 0; loud < 4; i++) { Heard(i); loud++; }
        switch (loud)
        {
            case int k when k > 2: Heard(k); break;
        }
        int late;
        if (loud > 100) late = loud;
        Heard(late); // It has no value here, which C# doesn't ask of a call that it leaves out
        Heard(Give(out int later)); // Never asked, so `loud` stays
        later = 3;
        Heard(needs.Sum(x => { var (c, d) = (x, later); return c * d; }));
        Loud += later;
        Louder(10);
        Handed();
        Renamed();
        Hushed(1);
        void Each() => needs.ForEach(x => { int low = 0; if (x > 1) low = x; Heard(low); });
        Each();
    }

    partial void Weighed(Slot[] slots, Sack sack, int? most, List<int> all, int now);
    partial void Held(Sack sack);
    partial void Paid(float gold);
    partial void Told(string text);

    // ...whatever it holds, and whatever makes of it what the method takes
    void Handed()
    {
        var slots = new[] { new Slot { count = loud } };
        var sack = new Sack();
        int? most = loud;
        var all = new List<int> { loud };
        Weighed(slots, sack, most, all, ++loud);
        const int few = 2;
        Heard(few * Next());
        var purse = new Purse(5);
        Heard((int)purse);
        Paid(purse);
        Told($"{purse} left");
        Told("at least " + purse);
        var keys = bag.Keys;
        Heard(keys.Count + Next());
        var full = new Sack();
        Held(full); // A sack that other lines use is no copy for this
        full.Fill(1);
        Held(full);
    }

    // ...by a name that something else had before, or that is another name for it
    void Renamed()
    {
        var rows = new List<List<int>> { new List<int> { 1 }, new List<int> { 2, 3 } };
        var waiting = new Queue<int>();
        waiting.Enqueue(5);
        while (waiting.TryDequeue(out var row)) over += row;
        if (over > 90) over = 0;
        else if (byId.TryGetValue(over, out var spot)) over += spot.Item1;
        for (int i = 0; i < rows.Count; i++)
        {
            var row = rows[i];
            row.Add(over);
            Heard(row.Count + Next());
            var spot = rows[0];
            spot.Add(i);
            Heard(spot.Count + Next());
        }
        for (int turn = 0; over % 4 != 0; turn++)
        {
            over++;
            Heard(turn + Next());
        }
        int kept = over * 10;
        rows.ForEach(of => { var kept = rows[1]; kept.Add(of.Count); Heard(kept.Count + Next()); });
        over += kept + rows[1].Count;
        var all = new List<int> { over };
        var also = all;
        Heard(also.Count + Next());
        var full = new Sack();
        full.Fill(1);
        var same = full;
        same.Fill(2);
        Held(full);
        int first = 0, tall = over;
        var top = rows[first++];
        Heard(top.Count + Next());
        int Twice() => tall * 2;
        Heard(Twice() + Next());
    }

    void Hushed(int by) => Heard(by--);

    // ...and in a helper, what it looks up
    void Louder(int by)
    {
        var own = GetComponent<Pack>();
        own.Loud += by;
        Met(own);
        var at = transform;
        at.localPosition += new Vector3(0, by, 0);
        Moved(at);
        last = (int)transform.localPosition.y;
        var mate = friend;
        Met(mate);
        var spot = friend.transform;
        Moved(spot);
    }
}
