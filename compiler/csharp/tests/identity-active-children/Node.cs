using System.Collections.Generic;
using PurrNet.Cheetah;

// Every object of the tree: what Unity sent it, counted, and every message any of them heard, in order, in `said`:
// the node's number and the message, 1 Awake, 2 OnEnable, 3 OnDisable, 4 Start, 5 OnDestroy (`said` 153: node 15's
// OnDestroy)
public class Node : SimulatedIdentity
{
    public int n;
    public int awakes, enables, disables, starts, updates;
    public static List<int> said = new List<int>();

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        awakes++;
        said.Add(n * 10 + 1);
    }

    [On<Events.Enabled>]
    void OnEnabled(Events.Enabled e)
    {
        enables++;
        said.Add(n * 10 + 2);
    }

    [On<Events.Disabled>]
    void OnDisabled(Events.Disabled e)
    {
        disables++;
        said.Add(n * 10 + 3);
    }

    [On<Events.Spawned>]
    void OnSpawned(Events.Spawned e)
    {
        starts++;
        said.Add(n * 10 + 4);
    }

    [On<Events.Destroyed>]
    void OnDestroyed(Events.Destroyed e) => said.Add(n * 10 + 5);

    [Simulate] public void OnTick() => updates++;
}
