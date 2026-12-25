using System.Collections.Generic;
using PurrNet.Cheetah;

// A registry kept in methods the simulation runs: the adding and the removing are no statements of the simulation's,
// the entity being in the query for as long as it has the class. A `static readonly` list that code changes is
// a registry too.
public class Node : SimulatedIdentity
{
    public static readonly List<Node> Nodes = new List<Node>();

    public int amount = 100;
    public int rank;

    [On<Events.EarlySpawned>]
    void Init(Events.EarlySpawned spawned)
    {
        Nodes.Add(this);
        rank = 1;
    }

    [On<Events.Destroyed>]
    void Gone(Events.Destroyed destroyed) => Nodes.Remove(this);

    // A static method of the class that goes through the list: a function handed the query
    public static Node Richest()
    {
        Node best = null;
        int most = 0;
        for (int i = 0; i < Nodes.Count; i++)
        {
            Node node = Nodes[i];
            if (node.amount <= most) continue;
            most = node.amount;
            best = node;
        }
        return best;
    }

    [Simulate]
    void Rank()
    {
        rank = Richest() == this ? 1 : 2;
    }
}
