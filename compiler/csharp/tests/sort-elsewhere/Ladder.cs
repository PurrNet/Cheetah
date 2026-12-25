using System.Collections.Generic;
using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ladder());
    }
}

// Sorts by a comparison and by a comparer that another file declares (Orders.cs)
public class Ladder : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public int highest, lowest;

    [Simulate]
    void Rank()
    {
        scores.Sort(Orders.HighestFirst);
        highest = scores.Count > 0 ? scores[0] : 0;
        scores.Sort(new LowestFirst());
        lowest = scores.Count > 0 ? scores[0] : 0;
    }
}
