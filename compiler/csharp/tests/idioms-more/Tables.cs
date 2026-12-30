using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public enum Team { Red, Blue }

// A table in a class that is no simulated one
public static class Luck
{
    public static readonly HashSet<int> Numbers = new HashSet<int> { 3, 7, 11 };
}

// Tables written where they are declared, and .NET's own for whole arrays: `static readonly` rows, dictionaries and
// text (which no constant holds: the match keeps them), dictionaries with their items, every value of an enum,
// `Array.Clear`, `Fill`, `Reverse` and `Copy`. Held tick by tick to what C# itself gives (idioms-more.csharp.expected).
public class Tables : SimulatedIdentity
{
    static readonly int[][] Lines = { new[] { 0, 1, 2 }, new[] { 3, 4, 5 }, new[] { 6, 7, 8 }, new[] { 0, 4, 8 }, new[] { 2, 4, 6 } };
    static readonly Team[] Teams = (Team[])Enum.GetValues(typeof(Team));
    static readonly string[] Names = { "ann", "bo", "cy" };
    static readonly Dictionary<string, int> Prices = new Dictionary<string, int> { ["ax"] = 4, ["bow"] = 9 };

    public int ticks;

    [Simulate]
    void Count() { ticks++; }

    // Three in a row
    int[] board = new int[9];
    Team turn;
    public int winner, moves;

    [Simulate]
    void Play()
    {
        int spot = (ticks * 7 + ticks / 5) % 9;
        for (int i = 0; i < 9 && board[spot] != 0; i++) spot = (spot + 1) % 9;
        if (board[spot] != 0)
        {
            Array.Clear(board, 0, board.Length);
            moves = 0;
            return;
        }
        board[spot] = turn == Team.Red ? 1 : 2;
        moves++;
        turn = turn == Team.Red ? Team.Blue : Team.Red;
        foreach (var line in Lines)
        {
            if (board[line[0]] == 0 || board[line[0]] != board[line[1]] || board[line[1]] != board[line[2]]) continue;
            winner = board[line[0]] * 10 + line[0];
            Array.Clear(board, 0, board.Length);
            moves = 0;
            break;
        }
    }

    // A cooldown for each value of an enum
    Dictionary<Team, float> cooldown = new Dictionary<Team, float> { { Team.Red, 1f }, { Team.Blue, 2f } };
    public int cools;

    [Simulate]
    void Cooldowns()
    {
        foreach (Team t in Enum.GetValues(typeof(Team)))
        {
            cooldown[t] = Mathf.Max(0f, cooldown[t] - 0.25f);
            if (cooldown[t] > 0f) continue;
            cooldown[t] = t == Team.Red ? 1f : 0.75f;
            cools += (int)t + 1;
        }
    }

    public int looked;

    [Simulate]
    void Look()
    {
        looked = Enum.GetValues(typeof(Team)).Length * 10 + Enum.GetNames(typeof(Team)).Length + Teams.Length * 100;
        var all = (Team[])Enum.GetValues(typeof(Team));
        foreach (var t in all) looked += (int)t;
        all[0] = Team.Blue;
        looked += (int)all[0] * 1000;
        looked += Names[ticks % Names.Length].Length * 10000;
        if (Prices.TryGetValue(ticks % 2 == 0 ? "bow" : "sling", out int price)) looked += price;
        looked += Prices["ax"] + Prices.Count + (Luck.Numbers.Contains(ticks % 13) ? 5 : 0);
        var made = new Dictionary<int, int> { { ticks, 3 }, { ticks + 1, 4 }, { ticks + 2, 5 } };
        foreach (var pair in made) looked += pair.Key * pair.Value;
    }

    // Arrays whole and in part, one copied within itself both ways
    int[] a = { 1, 2, 3, 4, 5, 6 };
    float[] f = new float[5];
    public int copied, filled;

    static int Hash(int[] values)
    {
        int h = 7;
        foreach (int v in values) h = h * 31 % 1000003 + v;
        return h;
    }

    [Simulate]
    void Whole()
    {
        int[] b = new int[6];
        Array.Copy(a, b, 4);
        Array.Reverse(b);
        Array.Copy(b, 1, a, 2, 3);
        Array.Copy(a, 0, a, 1, 4);
        Array.Copy(a, 2, a, 0, 3);
        Array.Copy(a, ticks % 3, a, ticks % 2, 3);
        a[ticks % 6] += ticks;
        if (ticks % 5 == 0) Array.Clear(a, 1, 2);
        Array.Reverse(a, 1, ticks % 5);
        copied = (Hash(a) * 3 + Hash(b)) % 1000003;
        Array.Fill(f, ticks * 0.5f);
        Array.Fill(f, -1, 1, 2);
        filled = 0;
        foreach (float v in f) filled = filled * 7 % 10007 + (int)(v * 2);
    }

    // C# finds each place before it works the values out: where the values move `next`, what they fill is the slot it was at
    int[] slots = new int[4];
    int next;
    public int stored, got;

    (int, int) Take() { next = (next + 1) % slots.Length; return (next, ticks); }
    int Step() { next = (next + 1) % slots.Length; return ticks * 2; }
    int Move(ref int at) { at = (at + 1) % slots.Length; return at; }

    [Simulate]
    void Store()
    {
        (got, slots[next]) = Take();
        stored = Hash(slots);
        (got, slots[next]) = (Step(), 7 + ticks);
        stored = (stored * 3 + Hash(slots)) % 1000003;
        (slots[next], got) = (got, Step());
        stored = (stored * 3 + Hash(slots)) % 1000003;
        int at = ticks % 4;
        (slots[at], got) = (ticks * 3, Move(ref at));
        slots[at] = got = Move(ref at) + ticks;
        (slots[at], slots[(next + 1) % 4]) = Take();
        stored = (stored * 3 + Hash(slots) + got) % 1000003;
    }

    // ...from the left, also where finding one moves what finds the next, and by a property, a `ref` local and from the end
    int[][] grid = { new int[4], new int[4], new int[4], new int[4] };
    public int found;

    int Slot => next;
    static void Bump(ref int at, int by) => at += by;
    int Next() { next = (next + 1) % slots.Length; return next; }

    [Simulate]
    void Find()
    {
        int at = ticks % 3;
        (slots[at], slots[++at]) = (ticks, ticks * 2);
        (slots[at], slots[Move(ref at)]) = (ticks * 3, ticks * 4);
        (grid[Next()][Next()], got) = (ticks, Next());
        grid[Next()][Move(ref at)] = got = ticks;
        (int, int) pair;
        (got, slots[next]) = pair = Take();
        found = pair.Item1 * 100 + got;
        (got, slots[^(next + 1)]) = Take();
        (slots[^(at + 1)], got) = (ticks * 5, Move(ref at));
        ref int same = ref at;
        (slots[same], got) = (ticks * 6, Move(ref at));
        (next, slots[Slot]) = ((next + 3) % slots.Length, ticks * 7);
        slots[slots[0] % 4] = slots[0] = ticks * 8;
        found = (found * 31 + Hash(slots)) % 1000003;
        this.slots[this.slots[1] % 4] = this.slots[1] = ticks * 8 + 3;
        slots[same] = at = 2;
        (slots[at], slots[same]) = (Move(ref at), ticks * 9);
        Bump(ref grid[Next()][Next()], 5);
        foreach (var row in grid) found = (found * 31 + Hash(row)) % 1000003;
        found = (found * 31 + Hash(slots) + got) % 1000003;
    }
}
