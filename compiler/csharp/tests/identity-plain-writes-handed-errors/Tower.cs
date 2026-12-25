using System.Collections.Generic;
using PurrNet.Cheetah;

public class Tower : SimulatedIdentity
{
    public List<int> scores = new List<int>();
    public int floors;

    [Simulate]
    void Grow() { floors++; Scoring.Add(scores, floors); }
}
