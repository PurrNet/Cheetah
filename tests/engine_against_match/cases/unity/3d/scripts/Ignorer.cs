using PurrNet.Cheetah;
using UnityEngine;

// Has its collider pass another's from a tick on
public class Ignorer : SimulatedIdentity
{
    public GameObject floor;
    public int when = 30, ticks;

    [Simulate]
    void FixedUpdate()
    {
        ticks++;
        if (ticks == when) Physics.IgnoreCollision(GetComponent<Collider>(), floor.GetComponent<Collider>());
    }
}
