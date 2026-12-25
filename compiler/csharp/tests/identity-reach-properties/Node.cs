using System.Collections.Generic;
using PurrNet.Cheetah;

public class Node : SimulatedIdentity
{
    public static readonly List<Node> Nodes = new List<Node>();

    public int amount = 10;
    public int maxHarvesters = 2;
    public int harvesters, rested;

    // The component's own: its code reads its fields alone. The simulation first names them in FindBest, which only
    // an override calls, and in that override's helper
    public bool IsDepleted => amount <= 0;
    public bool HasRoom => harvesters < maxHarvesters;

    [On<Events.EarlySpawned>]
    void Init(Events.EarlySpawned spawned)
    {
        Nodes.Add(this);
    }

    // A harvester leaves every other tick
    [Simulate]
    void Rest()
    {
        rested++;
        if (rested % 2 == 0)
            Release();
    }

    public bool Reserve()
    {
        if (!HasRoom || IsDepleted) return false;
        harvesters++;
        return true;
    }

    public void Release()
    {
        if (harvesters > 0) harvesters--;
    }

    public int Take(int requested)
    {
        int taken = requested < amount ? requested : amount;
        amount -= taken;
        return taken;
    }

    // The node with the most left that has room
    public static Node FindBest()
    {
        Node best = null;
        int most = 0;
        for (int i = 0; i < Nodes.Count; i++)
        {
            Node node = Nodes[i];
            if (node.IsDepleted || !node.HasRoom) continue; // expect: PCS0938
            if (node.amount > most)
            {
                most = node.amount;
                best = node;
            }
        }
        return best;
    }
}
