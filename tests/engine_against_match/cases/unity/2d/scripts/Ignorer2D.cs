using PurrNet.Cheetah;
using UnityEngine;

// Has its collider pass another's from a tick on
public class Ignorer2D : SimulatedIdentity
{
    public GameObject floor;
    public int when = 30, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) Physics2D.IgnoreCollision(GetComponent<Collider2D>(), floor.GetComponent<Collider2D>());
    }
}
