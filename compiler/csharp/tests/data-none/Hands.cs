using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

[Serializable]
public class Rack
{
    List<Tile> tiles = new List<Tile>();
    int chosen;

    public Tile Chosen => tiles[chosen];
    public Tile Coldest { get { Tile least = null; foreach (var t in tiles) if (least == null || t.heat < least.heat) least = t; return least; } }
    public int Count => tiles.Count;

    public Tile Named(int id) => tiles.Find(t => t.id == id);
    public Tile Hottest() { return tiles.OrderByDescending(t => t.heat).ThenBy(t => t.id).FirstOrDefault(); }
    public void Fill(int id, int heat) { tiles.Add(new Tile { id = id, heat = heat }); }
    public void Choose(int at) { chosen = at; }
    public void Drop() { tiles.RemoveAt(0); if (chosen >= tiles.Count) chosen = 0; }
}

// Methods and properties that give one of a list's, or none
public class Hands : SimulatedIdentity
{
    Rack rack = new Rack();
    List<Tile> own = new List<Tile>();
    public int ticks, state, found, changed, turns, sum;

    int Roll(int below) { state = (state * 1103 + 12345) % 65536; return state / 7 % below; }

    Tile First(int heat)
    {
        foreach (var tile in own)
            if (tile.heat >= heat) return tile;
        return null;
    }

    Tile At(int i) => i < own.Count ? own[i] : null;
    Tile Again(int heat) => First(heat);
    Tile Turned() { turns++; return own[turns % own.Count]; }
    Tile Maybe(int id) => id > 3 ? own.Find(t => t.id == id) : null;
    static Tile Of(Hands hands, int id) => hands.own.FirstOrDefault(t => t.id == id);
    Tile Last => own[own.Count - 1];

    [Simulate]
    void Tick()
    {
        ticks++;
        rack.Fill(Roll(10), Roll(8));
        own.Add(new Tile { id = Roll(9), heat = Roll(8) });

        var named = rack.Named(Roll(10));
        if (named != null) { named.Warm(3); found++; }
        rack.Hottest().heat -= 2;
        if (rack.Coldest is { } cold) cold.heat++;
        rack.Choose(Roll(rack.Count));
        rack.Chosen.heat += 2;
        var chosen = rack.Chosen;
        chosen.lit = !chosen.lit;
        found += rack.Named(4)?.heat ?? 1;

        var first = First(5);
        if (first != null) first.heat -= 4;
        Again(3)?.Warm(-1);
        if (At(Roll(6)) is { heat: < 3 } low) { low.heat += 3; changed++; }
        Turned().heat++;
        Of(this, 2)?.Warm(1);
        if (Maybe(Roll(9)) is { } maybe) maybe.heat = (maybe.heat + 2) % 9;
        Last.marks.Add(ticks);
        Last.heat = (Last.heat + 1) % 9;
        if (First(100) == null) changed += 2;

        if (rack.Count > 6) rack.Drop();
        if (own.Count > 6) own.RemoveRange(1, 3);
        sum = 0;
        foreach (var t in own) sum = (sum * 7 + t.id * 3 + t.heat + t.marks.Count) % 100003;
        for (int i = 0; i < rack.Count; i++) { rack.Choose(i); sum = (sum * 7 + rack.Chosen.id * 3 + rack.Chosen.heat + rack.Chosen.marks.Count + (rack.Chosen.lit ? 1 : 0)) % 100003; }
    }
}
