using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Tile
{
    public int id, heat;
    public bool lit;
    public List<int> marks = new List<int>();

    public void Warm(int by) { heat += by; marks.Add(heat); if (marks.Count > 3) marks.RemoveAt(0); }
}

// Asked for the short ways: `?.`, `??`, `is { }`, a name in a pattern
public class Asks : SimulatedIdentity
{
    List<Tile> tiles = new List<Tile>();
    Dictionary<int, Tile> byRow = new Dictionary<int, Tile>();
    public int ticks, state, read, compared, matched, looped, kept, rows, sum;

    int Roll(int below) { state = (state * 1103 + 12345) % 65536; return state / 7 % below; }

    [Simulate]
    void Tick()
    {
        ticks++;
        if (tiles.Count < 9) tiles.Add(new Tile { id = Roll(12), heat = Roll(6) });
        int id = Roll(12);

        read = read * 3 % 10007 + (tiles.Find(t => t.id == id)?.heat ?? 77);
        var one = tiles.FirstOrDefault(t => t.id == id);
        read += one?.marks.Count ?? 5;
        one?.Warm(2);
        tiles.Find(t => t.heat > 9)?.Warm(-4);
        int? heat = tiles.LastOrDefault(t => t.heat > 4)?.heat;
        if (heat.HasValue) read += heat.Value;

        if (one?.heat > 5) compared++;
        if (one?.heat != 3) compared += 2;
        if (tiles.Find(t => t.id == ticks % 12)?.lit == true) compared += 3;
        compared += one?.heat == 2 ? 7 : 1;

        if (tiles.Find(t => t.id == Next(id)) is { } next) next.heat++;
        if (ticks % 3 != 0 && tiles.Find(t => t.heat < 4) is { id: > 2, lit: false } cold && cold.marks.Count < 2)
        {
            cold.lit = true;
            matched = matched * 3 % 10007 + cold.id;
        }
        if (one is { heat: > 6 }) matched++;
        if (ticks % 4 == 0 && tiles.OrderByDescending(t => t.heat).FirstOrDefault() is Tile hot) hot.heat -= 5;
        else matched += 4;

        while (tiles.Find(t => t.heat > 7) is { } big) { big.heat -= 3; looped++; if (big.id == 4) continue; looped += 2; }

        var some = tiles.Find(t => t.id == 5) ?? tiles[0];
        some.heat++;
        if (tiles.Find(t => t.id == 6) == null) kept++;

        int row = Roll(4);
        var at = byRow.GetValueOrDefault(row);
        if (at == null) { at = new Tile { id = row }; byRow[row] = at; }
        at.Warm(1);
        rows = rows * 3 % 10007 + (byRow.GetValueOrDefault(Roll(5))?.heat ?? 9);
        var other = byRow.GetValueOrDefault(3);
        if (other != null && other.heat > 5) { other.heat = 0; other.lit = !other.lit; }

        var top = tiles.Where(t => t.id != 3).OrderBy(t => t.heat).ToList(); // expect: PCS0916
        if (top.Count > 1) { top.First().heat += 2; top.Last().marks.Clear(); }

        Pass();
        if (tiles.Count > 7) tiles.RemoveAt(Roll(7));
        sum = 0;
        foreach (var t in tiles) sum = (sum * 7 + t.id * 3 + t.heat + t.marks.Count + (t.lit ? 1 : 0)) % 100003;
        foreach (var pair in byRow) sum = (sum * 7 + pair.Key + pair.Value.heat) % 100003;
    }

    void Pass()
    {
        if (tiles.Find(t => t.id == 8) is not { } eight) return;
        eight.heat = ticks % 5;
        kept += 10;
    }

    static int Next(int id) => (id + 1) % 12;
}
