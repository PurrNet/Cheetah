using System.Collections.Generic;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;

// A leaderboard over a dictionary: an entry of one is read in a loop, and is no value a chain gives. By its keys, last,
// each of them lowers.
public class Board : SimulatedIdentity
{
    public Dictionary<PlayerID, int> scores = new Dictionary<PlayerID, int>();
    public PlayerID leader;
    public int points;

    [Simulate]
    void Entries()
    {
        leader = scores.OrderByDescending(k => k.Value).First().Key; // expect: PCS0300
        leader = scores.MaxBy(k => k.Value).Key; // expect: PCS0300
        foreach (var kv in scores.OrderByDescending(k => k.Value).Take(3)) points += kv.Value; // expect: PCS0300 PCS0916
        var list = scores.ToList(); // expect: PCS0300 PCS0916
        points += list.Count;
    }

    [Simulate]
    void Keys()
    {
        leader = scores.Keys.OrderByDescending(key => scores[key]).First();
        foreach (var id in scores.Keys.OrderByDescending(key => scores[key]).Take(3)) points += scores[id]; // expect: PCS0916
        var list = scores.Keys.OrderByDescending(key => scores[key]).ToList(); // expect: PCS0916
        points += list.Count;
    }
}
