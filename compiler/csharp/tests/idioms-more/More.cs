using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Item
{
    public string name = "none";
    public int price;
    public int[] bonus = new int[3];

    public Item() { }

    public Item(string n, int p)
    {
        name = n;
        price = p;
    }

    public int Total()
    {
        int t = price;
        foreach (var b in bonus) t += b;
        return t;
    }
}

[Serializable]
public struct Span
{
    public float min, max;

    public Span(float min, float max)
    {
        this.min = min;
        this.max = max;
    }

    public float At(float t) => Mathf.Lerp(min, max, t);
    public bool Has(float v) => v >= min && v <= max;
    public float Size => max - min;
}

public static class Util
{
    public const int Max = 99;

    public static int Wrap(this int v, int n) => ((v % n) + n) % n;
    public static T Pick<T>(this List<T> list, int i) where T : struct => list[i.Wrap(list.Count)];
    public static bool Near(this Vector3 a, Vector3 b, float d) => (a - b).sqrMagnitude < d * d;
}

// More of what gameplay scripts are made of (../idioms-run): a shop of data classes, extension methods, text built and
// split, a property that keeps itself in range, steering, tuples and local functions. Held tick by tick to what C#
// itself gives (idioms-more.csharp.expected).
public class More : SimulatedIdentity
{
    public int ticks;

    [Simulate]
    void Count() { ticks++; }

    public Span span = new Span(1f, 9f);
    public int spanAt;
    public bool spanHas;

    [Simulate]
    void Spans()
    {
        spanAt = (int)(span.At(ticks % 10 * 0.125f) * 1000);
        spanHas = span.Has(ticks) && span.Size > 7f;
    }

    List<Item> shop = new List<Item>();
    public int cost, cheapest, nameSum;

    [Simulate]
    void Shop()
    {
        shop.Add(new Item("i" + ticks, ticks * 7 % 13));
        if (shop.Count > 6) shop.RemoveAt(0);
        shop[ticks % shop.Count].bonus[ticks % 3] += 2;
        foreach (var item in shop) item.price += 1;
        cost = shop.Sum(i => i.Total());
        cheapest = shop.Min(i => i.price);
        var low = shop.OrderBy(i => i.price).ThenBy(i => i.name).First();
        nameSum = low.name.Length * 100 + low.price;
        shop.Sort((a, b) => a.price.CompareTo(b.price));
        shop.RemoveAll(i => i.price > 18);
    }

    HashSet<int> visited = new HashSet<int>();
    Stack<int> undo = new Stack<int>();
    public int seen, undone;

    [Simulate]
    void Visit()
    {
        if (!visited.Add(ticks * ticks % 17)) undo.Push(ticks);
        else if (undo.Count > 0 && undo.Peek() % 2 == 0) undone += undo.Pop();
        seen = visited.Count * 100 + undo.Count;
        if (visited.Count > 8) visited.Clear();
    }

    List<int> bag = new List<int> { 5, 8, 13, 21 };
    public int wrapped, picked, built;

    [Simulate]
    void Extended()
    {
        wrapped = (-ticks).Wrap(7) * Util.Max;
        picked = bag.Pick(ticks * 3 - 40);
        var text = new StringBuilder();
        for (int i = 0; i < ticks % 5; i++) text.Append(i).Append(',');
        text.Append("end");
        string s = text.ToString();
        string[] parts = s.Split(',');
        built = parts.Length * 100 + s.Length + s.IndexOf("end") * 1000 + (s.ToUpper() == "END" ? 5 : 0);
    }

    int _hp = 50;
    public int changes, hpNow;

    public int Hp
    {
        get => _hp;
        private set
        {
            int v = Mathf.Clamp(value, 0, 50);
            if (v == _hp) return;
            _hp = v;
            changes++;
        }
    }

    bool Alive => Hp > 0;

    [Simulate]
    void Life()
    {
        Hp -= ticks % 5 * 3;
        if (!Alive) Hp = 50;
        else if (Hp < 25 && ticks % 3 == 0) Hp += 10;
        hpNow = Hp;
    }

    Vector3 at, target = new Vector3(3, 0, 4);
    Vector2 stick;
    public int far, arrived, side, tilt;

    [Simulate]
    void Steer()
    {
        const float step = 0.4f;
        Vector3 to = target - at;
        float d = to.magnitude;
        if (d <= step)
        {
            at = target;
            target = new Vector3(-target.z, 0, target.x) * 0.9f;
            arrived++;
        }
        else at += to / d * step;
        if (at.Near(target, 1f)) arrived += 100;
        far = (int)(d * 1000);
        side = (int)(Vector3.Cross(Vector3.forward, to.normalized).y * 1000);
        stick = Vector2.Lerp(stick, new Vector2(to.x, to.z), 0.5f);
        tilt = (int)(stick.x * 100) + (int)(stick.y * 100) * 1000;
        if (float.IsNaN(d)) far = -1;
    }

    (int lo, int hi) Ends(List<int> list)
    {
        int lo = int.MaxValue, hi = int.MinValue;
        foreach (int v in list)
        {
            if (v < lo) lo = v;
            if (v > hi) hi = v;
        }
        return (lo, hi);
    }

    public int spread, letters, hash;
    public long big;
    byte small;
    public int smallNow;

    [Simulate]
    void Numbers()
    {
        var (lo, hi) = Ends(bag);
        spread = hi - lo;
        bag[ticks % bag.Count] = (bag[ticks % bag.Count] * 5 + ticks) % 97;
        int Letter(char c) => c - 'a' + 1;
        letters = 0;
        foreach (char c in "cheetah") letters += Letter(c) * (ticks % 3 + 1);
        big = big * 31 + ticks;
        small += 37;
        smallNow = small;
        hash = 17;
        foreach (int v in bag) hash = hash * 31 ^ v;
        if (int.TryParse("12" + ticks % 10, out int parsed)) spread += parsed;
    }
}
