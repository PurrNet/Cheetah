using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Main : IScene { }

// Two places that would have the same list or array (PCS0402): the fix gives the second a copy, written as C# copies each.
public class Copies : SimulatedIdentity
{
    public List<int> cards = new List<int>(), kept = new List<int>();
    public int[] costs = new int[2], spare = new int[2], best = new int[2];

    [Simulate]
    void Tick()
    {
        kept = new List<int>(cards);
        spare = (int[])costs.Clone(); // the whole array
        best = (int[])(costs.Length > 1 ? costs : spare).Clone();
        cards.Add(kept.Count);
        costs[0] += spare[0] + best[1];
    }
}
