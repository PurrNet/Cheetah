using PurrNet.Cheetah;
using UnityEngine;

public class Chaser : SimulatedIdentity
{
    public Body target;
    public float speed;

    // What it reads of the other entity is the entity as the tick started, which no system of this tick writes: the
    // chasers move on every thread, each its own Transform
    [Simulate]
    void Chase()
    {
        var seen = target.Previous();
        if (seen == null) return;
        var to = seen.transform.localPosition - transform.localPosition;
        transform.localPosition += to.normalized * speed * Match.deltaTime;
    }
}
