using PurrNet.Cheetah;
using UnityEngine;

// What the sweeper's loops go over. The mortal one destroys itself in its first tick, while the loops wait.
public class Foe : SimulatedIdentity
{
    public int hp = 10;
    public int rank;
    public int struck;
    public int seen;        // What the finder's loops leave on it (Finder.cs)
    public bool mortal;

    [Simulate] public void OnTick()
    {
        if (mortal) Destroy(gameObject);
    }
}
