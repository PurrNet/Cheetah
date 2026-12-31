using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

public struct Row
{
    public int stored;
    public int[] cells;
    public Row[] From { set { stored = value.Length; stored += value[0].stored; } }
    public Row[] Cells { set { cells[0] = value.Length; stored = value[0].cells[0]; } }
}

// Two places that would have the same list or array (PCS0402): the fix gives the second a copy, written as C# copies each.
// None where a copy isn't enough: the rows of a copied array still have the cells that the `set` changes.
public class Copies : SimulatedIdentity
{
    public List<int> cards = new List<int>(), kept = new List<int>();
    public Row[] rows = new Row[2], other = new Row[2];

    [Simulate]
    void Tick()
    {
        kept = cards;
        rows[0].From = rows; // its own array
        rows[1].From = kept.Count > 1 ? rows : other;
        rows[0].Cells = rows;
    }
}
