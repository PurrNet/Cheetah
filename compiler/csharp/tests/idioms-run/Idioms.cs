using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;

// The code gameplay scripts are mostly made of, as it is written in Unity: an inventory that stacks, a health struct
// with methods, a flood fill, flags, sorting and searching by hand, groups in a dictionary, helpers with optional and
// `ref` parameters, text, nullables, movement, a state machine with a timer. compiler/tests/e2e/idioms_run_test.c
// holds each field below, tick by tick, to what C# itself gives for this file (idioms-run.csharp.expected, which
// purr-cs writes by running it as plain C#).
public enum Kind { None, Sword, Bow, Potion = 10, Shield }

[Flags]
public enum Buff { None = 0, Haste = 1, Regen = 2, Armor = 4, All = Haste | Regen | Armor }

[Serializable]
public struct Stat
{
    public int current, max;

    public Stat(int m)
    {
        max = m;
        current = m;
    }

    public float Ratio => max == 0 ? 0f : (float)current / max;
    public bool Dead => current <= 0;
    public void Hit(int n) { current = Mathf.Max(0, current - n); }
}

[Serializable]
public struct Slot
{
    public Kind kind;
    public int count;

    public bool Empty => count == 0;
    public static Slot Of(Kind k, int n) => new Slot { kind = k, count = n };
}

public struct Cell : IEquatable<Cell>
{
    public int x, y;

    public Cell(int x, int y)
    {
        this.x = x;
        this.y = y;
    }

    public bool Equals(Cell o) => x == o.x && y == o.y;
    public override bool Equals(object o) => o is Cell c && Equals(c);
    public override int GetHashCode() => x * 397 ^ y;
    public static bool operator ==(Cell a, Cell b) => a.Equals(b);
    public static bool operator !=(Cell a, Cell b) => !a.Equals(b);
    public static Cell operator +(Cell a, Cell b) => new Cell(a.x + b.x, a.y + b.y);
}

public class Idioms : SimulatedIdentity
{
    const int Width = 5, Height = 4;
    static readonly int[] Costs = { 1, 3, 5, 7 };
    static readonly Cell[] Dirs = { new Cell(1, 0), new Cell(-1, 0), new Cell(0, 1), new Cell(0, -1) };

    public int ticks;

    [Simulate]
    void Count() { ticks++; }

    // An inventory: into the first slot that fits, else the first empty one
    Slot[] slots = new Slot[4];
    public int slotSum, added;

    bool AddItem(Kind kind, int amount)
    {
        for (int i = 0; i < slots.Length; i++)
        {
            if (slots[i].kind == kind && slots[i].count + amount <= 5)
            {
                slots[i].count += amount;
                return true;
            }
        }
        for (int i = 0; i < slots.Length; i++)
        {
            if (!slots[i].Empty) continue;
            slots[i] = Slot.Of(kind, amount);
            return true;
        }
        return false;
    }

    [Simulate]
    void Inventory()
    {
        Kind k = (Kind)(ticks % 3 + 1);
        if (k == (Kind)3) k = Kind.Potion;
        if (AddItem(k, ticks % 2 + 1)) added++;
        else slots[ticks % slots.Length] = default;
        slotSum = 0;
        foreach (var s in slots) slotSum = slotSum * 7 + s.count + (int)s.kind;
    }

    // A struct that starts as what its constructor makes, and changes itself
    public Stat health = new Stat(20);
    public int ratio, deaths;

    [Simulate]
    void Damage()
    {
        health.Hit(3);
        ratio = (int)(health.Ratio * 1000);
        if (health.Dead)
        {
            deaths++;
            health = new Stat(20 + deaths);
        }
    }

    // A flood fill with a queue and grids of its own
    public int filled, farthest;

    [Simulate]
    void Flood()
    {
        var seen = new Grid2<bool>(Width, Height);
        var dist = new Grid2<int>(Width, Height);
        var open = new Queue<Cell>();
        var start = new Cell(ticks % Width, ticks % Height);
        open.Enqueue(start);
        seen[start.x, start.y] = true;
        filled = 0;
        farthest = 0;
        while (open.Count > 0)
        {
            var at = open.Dequeue();
            filled++;
            farthest = Mathf.Max(farthest, dist[at.x, at.y]);
            foreach (var d in Dirs)
            {
                var to = at + d;
                if (to.x < 0 || to.y < 0 || to.x >= Width || to.y >= Height) continue;
                if (seen[to.x, to.y] || (to.x * 3 + to.y * 5 + ticks) % 4 == 0) continue;
                seen[to.x, to.y] = true;
                dist[to.x, to.y] = dist[at.x, at.y] + 1;
                open.Enqueue(to);
            }
        }
    }

    public Buff buffs;
    public int buffCount;

    [Simulate]
    void Buffs()
    {
        Buff b = (Buff)(1 << (ticks % 3));
        if ((buffs & b) != 0) buffs &= ~b;
        else buffs |= b;
        if (buffs.HasFlag(Buff.Armor)) buffs ^= Buff.Haste;
        buffCount = 0;
        for (int v = (int)buffs; v != 0; v >>= 1) buffCount += v & 1;
        if (buffs == Buff.All) buffs = Buff.None;
    }

    // Sorting, a binary search, a gcd, primes and digits, by hand
    public int sorted, found, gcd, primes, digits;

    [Simulate]
    void Algorithms()
    {
        int[] a = new int[8];
        for (int i = 0; i < a.Length; i++) a[i] = (i * 37 + ticks * 11) % 23;
        for (int i = 0; i < a.Length - 1; i++)
        {
            for (int j = 0; j < a.Length - i - 1; j++)
            {
                if (a[j] > a[j + 1])
                {
                    int t = a[j];
                    a[j] = a[j + 1];
                    a[j + 1] = t;
                }
            }
        }
        sorted = 0;
        for (int i = a.Length - 1; i >= 0; i--) sorted = (sorted * 5 + a[i]) % 100003;

        int lo = 0, hi = a.Length - 1;
        found = -1;
        while (lo <= hi)
        {
            int mid = (lo + hi) / 2;
            if (a[mid] == 9)
            {
                found = mid;
                break;
            }
            if (a[mid] < 9) lo = mid + 1;
            else hi = mid - 1;
        }

        int x = ticks * 12, y = 42;
        while (y != 0)
        {
            int r = x % y;
            x = y;
            y = r;
        }
        gcd = x;

        primes = 0;
        for (int n = 2; n < ticks * 3; n++)
        {
            bool prime = true;
            for (int d = 2; d * d <= n; d++)
            {
                if (n % d == 0)
                {
                    prime = false;
                    break;
                }
            }
            if (prime) primes++;
        }

        digits = 0;
        int value = ticks * 1234567;
        do
        {
            digits += value % 10;
            value /= 10;
        } while (value > 0);
    }

    // A dictionary of lists: found or made, and gone through backwards to take some out
    Dictionary<int, List<int>> groups = new Dictionary<int, List<int>>();
    public int grouped, biggest;

    [Simulate]
    void Groups()
    {
        int key = ticks % 4;
        if (!groups.TryGetValue(key, out var list))
        {
            list = new List<int>();
            groups[key] = list;
        }
        list.Add(ticks);
        for (int i = list.Count - 1; i >= 0; i--)
            if (list[i] % 5 == 0) list.RemoveAt(i);
        grouped = 0;
        biggest = -1;
        foreach (var pair in groups)
        {
            grouped += pair.Key * pair.Value.Count;
            if (biggest < 0 || pair.Value.Count > groups[biggest].Count) biggest = pair.Key;
        }
        foreach (var (k, v) in groups) grouped += v.Sum() * k;
    }

    // Helpers: optional and named arguments, `out`, `ref`, a generic one, one handed a lambda, one that calls itself
    static int Sum(int[] numbers)
    {
        int s = 0;
        foreach (int v in numbers) s += v;
        return s;
    }

    static int Scale(int v, int by = 2, bool negate = false) => negate ? -v * by : v * by;
    static int Fib(int n) => n < 2 ? n : Fib(n - 1) + Fib(n - 2);

    static bool Split(int v, out int tens, out int ones)
    {
        tens = v / 10;
        ones = v % 10;
        return tens > 0;
    }

    static void Swap<T>(ref T a, ref T b)
    {
        T t = a;
        a = b;
        b = t;
    }

    static int Best(List<int> items, Func<int, int> score)
    {
        int best = default;
        int most = int.MinValue;
        foreach (var i in items)
        {
            int s = score(i);
            if (s > most)
            {
                most = s;
                best = i;
            }
        }
        return best;
    }

    public int weighted, summed, scaled, fib, split, swapped, best;

    [Simulate]
    void Calls()
    {
        int total = 0;
        foreach (var c in Costs) total += c;
        int roll = ticks * 7 % total;
        weighted = -1;
        for (int i = 0; i < Costs.Length; i++)
        {
            roll -= Costs[i];
            if (roll < 0)
            {
                weighted = i;
                break;
            }
        }
        summed = Sum(new[] { 1, 2, ticks }) + Sum(new int[0]) + Sum(new[] { ticks, ticks });
        scaled = Scale(ticks) + Scale(ticks, negate: true) * 100 + Scale(by: 3, v: ticks);
        fib = Fib(ticks % 10);
        split = Split(ticks * 3, out int tens, out var ones) ? tens * 100 + ones : -ones;
        int p = ticks, q = 100;
        Swap(ref p, ref q);
        swapped = p * 1000 + q;
        best = Best(new List<int> { 4, ticks, 9, 2 }, v => v % 7);
    }

    public int textLength, words;
    string title = "";

    [Simulate]
    void Text()
    {
        title = ticks % 2 == 0 ? "even" : "odd";
        title += " " + ticks.ToString();
        string pad = ticks.ToString("D3");
        textLength = title.Length * 100 + pad.Length;
        if (title.StartsWith("even")) textLength++;
        if (title.Contains("d 1")) textLength += 7;
        words = 0;
        foreach (char ch in title)
            if (ch >= '0' && ch <= '9') words = words * 10 + (ch - '0');
        switch (title)
        {
            case "odd 3":
                words += 1000;
                break;
            case "even 4":
            case "even 6":
                words += 2000;
                break;
            default:
                break;
        }
    }

    // What may be nothing, bits, and conditionals in a chain
    int? target;
    public int picked, bits, graded;

    [Simulate]
    void Maybe()
    {
        if (ticks % 3 == 0) target = null;
        else if (ticks % 3 == 1) target = ticks;
        picked = target ?? -1;
        if (target.HasValue && target.Value > 5) picked += 100;
        if (target is int t && t % 2 == 0) picked += 1000;
        bits = (ticks << 3 | ticks >> 1) ^ 0x2A & ~1;
        bits = unchecked(bits * 31 + 77777);
        graded = ticks > 12 ? 3 : ticks > 8 ? 2 : ticks > 4 ? 1 : 0;
    }

    // Movement with a bounce, its floats told as whole numbers
    public int moved, angle, clamped;
    Vector3 at, velocity = new Vector3(1, 0, 2);

    [Simulate]
    void Move()
    {
        velocity.y -= 0.5f;
        at += velocity * 0.25f;
        if (at.y < -2f)
        {
            at.y = -2f;
            velocity.y = -velocity.y * 0.5f;
        }
        at = new Vector3(Mathf.Repeat(at.x, 4f), at.y, Mathf.PingPong(at.z, 3f));
        moved = Mathf.RoundToInt((at.x + at.y * 10 + at.z * 100) * 16);
        clamped = (int)(Mathf.Clamp(at.magnitude, 0.5f, 2.5f) * 64) + Mathf.FloorToInt(-at.x) * 1000 + Mathf.CeilToInt(at.z) * 100;
        var cell = new Vector2Int(Mathf.FloorToInt(at.x), Mathf.FloorToInt(at.z));
        angle = cell.x * 10 + cell.y + (Vector3.Dot(at.normalized, Vector3.right) > 0.5f ? 1000 : 0);
    }

    // Loops left early, and a `continue` inside a `switch`
    public int nested, jumped;

    [Simulate]
    void Leave()
    {
        nested = -1;
        bool done = false;
        for (int i = 0; i < 6 && !done; i++)
        {
            for (int j = 0; j < 6; j++)
            {
                if (i * j != ticks) continue;
                nested = i * 10 + j;
                done = true;
                break;
            }
        }
        jumped = 0;
        for (int i = 0; i < 4; i++)
        {
            switch (i)
            {
                case 1: continue;
                case 3: break;
            }
            jumped += i + 1;
        }
    }

    // A state machine with a timer, and a little LINQ
    enum State { Idle, Chase, Flee }

    State state;
    float timer;
    public int stateNow, linq;

    [Simulate]
    void Think()
    {
        timer += 0.25f;
        switch (state)
        {
            case State.Idle when timer >= 1f: Go(State.Chase); break;
            case State.Chase when timer >= 0.75f: Go(State.Flee); break;
            case State.Flee:
                if (timer >= 0.5f) Go(State.Idle);
                break;
        }
        stateNow = (int)state * 10 + (int)(timer * 4);
        var all = Enumerable.Range(1, ticks).Where(n => n % 2 == 1).Select(n => n * n).ToList(); // expect: PCS0916
        linq = all.Sum() + all.Count * 1000 + (all.Any(n => n > 50) ? 1 : 0) + all.OrderByDescending(n => n % 7).First() + all.LastOrDefault() + all.Max();
    }

    void Go(State next)
    {
        state = next;
        timer = 0;
    }
}
