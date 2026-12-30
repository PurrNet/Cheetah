using System;
using System.Linq;
using PurrNet.Cheetah;

// Methods and properties that give one of an array's, or none: by a loop, a search, the best so far
public class Slots : SimulatedIdentity
{
    Tile[] tiles = { new() { id = 1 }, new() { id = 2 }, new() { id = 3, heat = 4 }, new() { id = 4 } };
    public int ticks, state, found, placed, sum;

    int Roll(int below) { state = (state * 1103 + 12345) % 65536; return state / 7 % below; }

    Tile Free()
    {
        foreach (var tile in tiles)
            if (tile.heat == 0) return tile;
        return null;
    }

    Tile Named(int id) => tiles.FirstOrDefault(t => t.id == id);
    Tile Lit { get { foreach (var tile in tiles) if (tile.lit) return tile; return null; } }

    Tile Hottest()
    {
        Tile best = null;
        foreach (var tile in tiles)
            if (best == null || tile.heat > best.heat) best = tile;
        return best;
    }

    [Simulate]
    void Tick()
    {
        ticks++;
        var free = Free();
        if (free != null) { free.heat = 1 + Roll(5); found++; }
        else found += 10;
        Named(Roll(6))?.Warm(2);
        var hot = Hottest();
        hot.heat = hot.heat > 3 ? hot.heat - 3 : 0;
        if (ticks % 3 == 0) hot.lit = !hot.lit;
        if (Lit is { } lit) lit.marks.Add(ticks);
        foreach (var tile in tiles)
            if (tile.heat == 4) placed = placed * 5 % 10007 + Array.IndexOf(tiles, tile);
        sum = 0;
        foreach (var t in tiles) sum = (sum * 7 + t.id * 3 + t.heat + t.marks.Count + (t.lit ? 1 : 0)) % 100003;
    }
}
