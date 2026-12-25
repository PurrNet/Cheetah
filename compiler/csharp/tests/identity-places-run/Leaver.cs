using PurrNet.Cheetah;
using UnityEngine;

// Leaves the anchor, keeping its place in the world
public class Leaver : SimulatedIdentity
{
    public int wait = 2;                // Ticks until it acts: its parent is given in the first
    public bool free;
    public Vector3 place;

    [Simulate]
    void Leave()
    {
        if (wait > 0)
        {
            wait -= 1;
            return;
        }
        transform.parent = null;
    }

    [Simulate]
    void Look()
    {
        free = transform.parent == null;
        place = transform.position;
    }
}
